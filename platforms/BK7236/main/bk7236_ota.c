#include <string.h>
#include <stdlib.h>
#include <stdint.h>

#include "../../../src/new_common.h"
#include "../../../src/new_cfg.h"

#include <driver/flash.h>
#include <driver/flash_partition.h>
#include <lwip/sockets.h>
#include <os/mem.h>
#include "xz.h"
#include "bk7236_factory.h"

#include "../../../src/hal/hal_ota.h"
#include "../../../src/httpclient/http_client.h"
#include "../../../src/logging/logging.h"
#include "../../../src/httpserver/new_http.h"

enum {
	SECTOR_SIZE = 0x1000,
	MIN_STAGING = CONFIG_OTA_PARTITION_OFFSET,
	MANAGER_START = CONFIG_OTA_MANAGER_PARTITION_OFFSET,
	MANAGER_END = MANAGER_START + CONFIG_OTA_MANAGER_PARTITION_SIZE,
	PCZL_HEADER_SIZE = 64,
	XZ_DICTIONARY_SIZE = 4096,
	APP_CAPACITY = CONFIG_APPLICATION_PARTITION_SIZE / 34 * 32
};

_Static_assert(CONFIG_OBK_LFS_PARTITION_OFFSET + CONFIG_OBK_LFS_PARTITION_SIZE == MIN_STAGING,
	"LittleFS must end before the OTA staging partition");
_Static_assert(MIN_STAGING + CONFIG_OTA_PARTITION_SIZE == MANAGER_START &&
	CONFIG_OTA_MANAGER_PARTITION_SIZE == 2 * SECTOR_SIZE,
	"PCZL staging must end at the two bootloader bookkeeping sectors");

static bool stageBusy;

bk_err_t __real_bk_flash_erase_sector(uint32_t address);
bk_err_t __real_bk_flash_write_bytes(uint32_t address, const uint8_t *buffer, uint32_t size);

static uint32_t read_le32(const uint8_t *p)
{
	return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void write_le32(uint8_t *p, uint32_t value)
{
	for (unsigned i = 0; i < 4; i++)
		p[i] = (uint8_t)(value >> (8 * i));
}

static bool valid_package_size(size_t length)
{
	return length >= PCZL_HEADER_SIZE + 24 && length <= MANAGER_START - MIN_STAGING;
}

enum { MANAGER_RECORD_SIZE = 64 };
static const uint32_t managerMagic = UINT32_C(0xabcddcba);

static void make_manager_record(uint8_t *record, size_t length)
{
	memset(record, 0, MANAGER_RECORD_SIZE);
	write_le32(record, managerMagic);
	write_le32(record + 8, length);
	record[0x19] = 1;
	write_le32(record + 0x1c, 0x10000);
	write_le32(record + 0x20, (2244 + 1556 + 8) * 1024);
	write_le32(record + 0x30, 1);
	uint32_t checksum = 0;
	for (size_t i = 8; i < MANAGER_RECORD_SIZE; i++)
		checksum += record[i];
	write_le32(record + 4, checksum);
}

// A torn marker cannot arm an update. With the second manager sector and
// first sector's unused space erased, a torn record can be reclaimed. Its
// fixed fields must still be compatible with the handoff template, including
// when a previous reclaim lost power while erasing some of those fields.
static bool manager_available(uint8_t *sector, bool *needsErase)
{
	if (bk_flash_read_bytes(MANAGER_START + SECTOR_SIZE, sector, SECTOR_SIZE) != BK_OK)
		return false;
	for (size_t i = 0; i < SECTOR_SIZE; i++) {
		if (sector[i] != 0xff)
			return false;
	}

	if (bk_flash_read_bytes(MANAGER_START, sector, SECTOR_SIZE) != BK_OK)
		return false;
	for (size_t i = MANAGER_RECORD_SIZE; i < SECTOR_SIZE; i++) {
		if (sector[i] != 0xff)
			return false;
	}

	const uint32_t marker = read_le32(sector);
	if (marker != UINT32_MAX) {
		if (marker == managerMagic || (marker & managerMagic) != managerMagic)
			return false;
		uint8_t record[MANAGER_RECORD_SIZE];
		make_manager_record(record, 0);
		// Skip the checksum and length, which depend on the old package.
		for (size_t i = 12; i < sizeof(record); i++) {
			if ((sector[i] & record[i]) != record[i])
				return false;
		}
		*needsErase = true;
		return true;
	}

	*needsErase = false;
	for (size_t i = 4; i < MANAGER_RECORD_SIZE; i++)
		*needsErase |= sector[i] != 0xff;
	return true;
}

static bool valid_header(const uint8_t *header, size_t length)
{
	const uint32_t imageSize = read_le32(header + 16);

	// Require the full, single-app package emitted by the BK7236 packer.
	return read_le32(header) == 0x004d4d4d && read_le32(header + 4) == 0x4c5a4350 &&
		read_le32(header + 8) == read_le32(header + 12) &&
		imageSize >= 32 && imageSize <= APP_CAPACITY && imageSize % 32 == 0 &&
		read_le32(header + 20) == imageSize && read_le32(header + 24) == PCZL_HEADER_SIZE &&
		read_le32(header + 28) == 0 && read_le32(header + 32) == length - PCZL_HEADER_SIZE &&
		read_le32(header + 40) == 0 && read_le32(header + 44) == XZ_DICTIONARY_SIZE &&
		read_le32(header + 48) == 0x00020000 && read_le32(header + 52) == 0 &&
		read_le32(header + 56) == 0 && read_le32(header + 60) == 0;
}

static bool valid_app_vectors(const uint8_t *vectors, size_t imageSize)
{
	const uint32_t initialStack = read_le32(vectors);
	const uint32_t entry = read_le32(vectors + 4);
	const uint32_t appXipStart = 0x02010000;
	return initialStack > 0x28000000 && initialStack <= 0x280a0000 &&
		(initialStack & 7) == 0 && (entry & 1) != 0 &&
		(entry & ~1u) >= appXipStart && (entry & ~1u) - appXipStart < imageSize;
}

// Validate decompression and app vectors before arming the stock loader.
// A transport CRC alone cannot establish that the XZ payload is installable.
static bool staged_payload_matches(uint32_t address, size_t length, const uint8_t *header, uint8_t *sector)
{
	if (bk_flash_read_bytes(address, sector, PCZL_HEADER_SIZE) != BK_OK ||
		memcmp(sector, header, PCZL_HEADER_SIZE) != 0)
		return false;

	uint8_t output[512];
	uint8_t vectors[8];
	const size_t expectedSize = read_le32(header + 16);
	size_t outputSize = 0;
	size_t offset = PCZL_HEADER_SIZE;
	uint32_t payloadCrc = 0;
	uint32_t imageCrc = 0;
	size_t outputSinceYield = 0;
	struct xz_buf buffer = { .in = sector, .out = output, .out_size = sizeof(output) };

	xz_crc32_init();
	struct xz_dec *decoder = xz_dec_init(XZ_PREALLOC, XZ_DICTIONARY_SIZE);
	if (decoder == NULL)
		return false;

	enum xz_ret result = XZ_OK;
	while (result == XZ_OK) {
		if (buffer.in_pos == buffer.in_size && offset < length) {
			size_t size = length - offset < SECTOR_SIZE ? length - offset : SECTOR_SIZE;
			if (bk_flash_read_bytes(address + offset, sector, size) != BK_OK)
				break;
			payloadCrc = xz_crc32(sector, size, payloadCrc);
			offset += size;
			buffer.in_size = size;
			buffer.in_pos = 0;
			rtos_delay_milliseconds(10);
		}

		const size_t previousInput = buffer.in_pos;
		buffer.out_pos = 0;
		result = xz_dec_run(decoder, &buffer);
		if (buffer.out_pos > expectedSize - outputSize ||
			(result == XZ_OK && buffer.in_pos == previousInput && buffer.out_pos == 0)) {
			result = XZ_DATA_ERROR;
			break;
		}

		if (outputSize < sizeof(vectors)) {
			size_t copy = sizeof(vectors) - outputSize;
			if (copy > buffer.out_pos)
				copy = buffer.out_pos;
			memcpy(vectors + outputSize, output, copy);
		}

		imageCrc = xz_crc32(output, buffer.out_pos, imageCrc);
		outputSize += buffer.out_pos;
		outputSinceYield += buffer.out_pos;
		if (outputSinceYield >= 32768) {
			outputSinceYield = 0;
			rtos_delay_milliseconds(10);
		}
	}
	xz_dec_end(decoder);

	return result == XZ_STREAM_END && offset == length && buffer.in_pos == buffer.in_size &&
		outputSize == expectedSize && payloadCrc == read_le32(header + 36) &&
		imageCrc == read_le32(header + 12) && valid_app_vectors(vectors, outputSize);
}

static bool receive_chunk(http_request_t *request, size_t *initialOffset, uint8_t *output, size_t length)
{
	size_t available = (size_t)request->bodylen - *initialOffset;
	size_t copied = available < length ? available : length;
	if (copied)
		memcpy(output, request->bodystart + *initialOffset, copied);
	*initialOffset += copied;
	while (copied < length) {
		int received = recv(request->fd, output + copied, length - copied, 0);
		if (received <= 0)
			return false;
		copied += received;
	}
	return true;
}

static bool program_flash(uint32_t address, const uint8_t *data, size_t length, bool eraseSector)
{
	flash_protect_type_t protection = bk_flash_get_protect_type();
	if (protection != FLASH_PROTECT_NONE && bk_flash_set_protect_type(FLASH_PROTECT_NONE) != BK_OK)
		return false;
	bool ok = (!eraseSector || __real_bk_flash_erase_sector(address) == BK_OK) &&
		(!length || __real_bk_flash_write_bytes(address, data, length) == BK_OK);
	if (protection != FLASH_PROTECT_NONE && bk_flash_set_protect_type(protection) != BK_OK)
		ok = false;
	return ok;
}

typedef struct {
	uint8_t *sector;
	size_t length;
	size_t written;
	uint32_t address;
	uint8_t header[PCZL_HEADER_SIZE];
} pczl_stage_t;

static char *stage_begin(pczl_stage_t *stage, size_t length)
{
	if (!valid_package_size(length))
		return "Invalid BK7236 PCZL package length";
	stage->length = length;
	stage->address = MANAGER_START - ((length + SECTOR_SIZE - 1) & ~(SECTOR_SIZE - 1));
	if (!BK7236_StorageLayoutSupported())
		return "Unsupported BK7236 bootloader or layout";
	bool needsErase;
	if (!manager_available(stage->sector, &needsErase))
		return "OTA bookkeeping is busy or unreadable";
	OTA_SetTotalBytes(length);
	return NULL;
}

static char *stage_sector(pczl_stage_t *stage, size_t size)
{
	if (stage->written == 0) {
		static const uint8_t xzHeader[] = { 0xfd, 0x37, 0x7a, 0x58, 0x5a, 0, 0, 1 };
		if (!valid_header(stage->sector, stage->length) ||
			memcmp(stage->sector + PCZL_HEADER_SIZE, xzHeader, sizeof(xzHeader)) != 0)
			return "Invalid BK7236 PCZL header";
		memcpy(stage->header, stage->sector, sizeof(stage->header));
	}

	memset(stage->sector + size, 0xff, SECTOR_SIZE - size);
	if (!program_flash(stage->address + stage->written, stage->sector, SECTOR_SIZE, true))
		return "Could not write PCZL staging sector";
	stage->written += size;
	OTA_IncrementProgress(size);
	// The URL client runs at application priority. Give the idle task CPU time
	// even when the next HTTP chunk is already buffered.
	rtos_delay_milliseconds(10);
	return NULL;
}

static char *stage_finish(pczl_stage_t *stage)
{
	if (stage->length == 0 || stage->written != stage->length)
		return "Incomplete PCZL upload";
	if (!staged_payload_matches(stage->address, stage->length, stage->header, stage->sector))
		return "Staged PCZL package failed verification";

	bool needsErase;
	if (!manager_available(stage->sector, &needsErase))
		return "OTA bookkeeping changed during staging";

	uint8_t record[MANAGER_RECORD_SIZE];
	uint8_t check[MANAGER_RECORD_SIZE];
	make_manager_record(record, stage->length);

	// The loader only recognizes the record once the magic has been committed.
	if ((needsErase && !program_flash(MANAGER_START, NULL, 0, true)) ||
		!program_flash(MANAGER_START + 4, record + 4, sizeof(record) - 4, false) ||
		bk_flash_read_bytes(MANAGER_START, check, sizeof(check)) != BK_OK ||
		read_le32(check) != 0xffffffff || memcmp(check + 4, record + 4, sizeof(record) - 4) != 0)
		return "Could not prepare OTA handoff";
	if (!program_flash(MANAGER_START, record, 4, false) ||
		bk_flash_read_bytes(MANAGER_START, check, sizeof(check)) != BK_OK ||
		memcmp(check, record, sizeof(record)) != 0)
		return "OTA handoff commit uncertain; inspect flash before reboot";
	CFG_IncrementOTACount();
	return NULL;
}


static char *stage_upload(http_request_t *request, pczl_stage_t *stage)
{
	char *error = stage_begin(stage, request->contentLength);
	size_t initialOffset = 0;
	while (!error && stage->written < stage->length) {
		size_t left = stage->length - stage->written;
		size_t size = left < SECTOR_SIZE ? left : SECTOR_SIZE;
		if (!receive_chunk(request, &initialOffset, stage->sector, size))
			return "Incomplete PCZL upload";
		error = stage_sector(stage, size);
	}
	return error ? error : stage_finish(stage);
}

int http_rest_post_flash(http_request_t *request, int startAddr, int maxAddr)
{
	if (strcmp(request->url, "api/ota") != 0 || request->contentLength < 0 ||
		!valid_package_size(request->contentLength) ||
		request->bodylen < 0 || request->bodylen > request->contentLength)
		return http_rest_error(request, 400, "Send a BK7236 PCZL package that fits the OTA partition");
	if (__atomic_test_and_set(&stageBusy, __ATOMIC_ACQUIRE))
		return http_rest_error(request, 409, "An OTA upload is already running");

	pczl_stage_t stage = { .sector = os_malloc(SECTOR_SIZE) };
	char *error = stage.sector ? stage_upload(request, &stage) : "No OTA staging buffer available";
	if (stage.sector)
		os_free(stage.sector);
	__atomic_clear(&stageBusy, __ATOMIC_RELEASE);

	if (error)
		return http_rest_error(request, 500, error);
	http_setup(request, httpMimeTypeJson);
	poststr(request, "{\"staged\":true,\"reboot_required\":true}");
	poststr(request, NULL);
	return 0;
}

#if ENABLE_SEND_POSTANDGET
typedef struct {
	httprequest_t request;
	pczl_stage_t stage;
	char url[256];
	char incoming[2048];
	uint8_t sector[SECTOR_SIZE];
	size_t pending;
	const char *error;
} pczl_download_t;

static int download_callback(httprequest_t *request)
{
	pczl_download_t *download = request->usercontext;
	pczl_stage_t *stage = &download->stage;
	httpclient_data_t *data = &request->client_data;

	if (request->state < 0) {
		download->error = "PCZL download failed";
		return 0;
	}
	if (request->state == 2) {
		const char *error = download->error ? download->error : stage_finish(stage);
		OTA_ResetProgress();
		__atomic_clear(&stageBusy, __ATOMIC_RELEASE);
		if (error) {
			addLogAdv(LOG_ERROR, LOG_FEATURE_OTA, "%s", error);
		} else {
			addLogAdv(LOG_INFO, LOG_FEATURE_OTA, "PCZL update staged. Restarting.");
			RESET_ScheduleModuleReset(3);
		}
		return 0;
	}
	if (request->state != 1)
		return 0;

	if (stage->length == 0) {
		if (request->client.response_code != 200 || data->is_chunked)
			download->error = "PCZL download requires an HTTP 200 response with Content-Length";
		else
			download->error = stage_begin(stage, data->response_content_len);
	}
	if (download->error)
		return 1;

	const uint8_t *input = (const uint8_t *)data->response_buf;
	size_t available = data->response_buf_filled;
	if (available > stage->length - stage->written - download->pending) {
		download->error = "PCZL download exceeded Content-Length";
		return 1;
	}

	while (available && !download->error) {
		size_t space = SECTOR_SIZE - download->pending;
		size_t copy = available < space ? available : space;
		memcpy(stage->sector + download->pending, input, copy);
		download->pending += copy;
		input += copy;
		available -= copy;
		if (download->pending == SECTOR_SIZE || stage->written + download->pending == stage->length) {
			download->error = stage_sector(stage, download->pending);
			download->pending = 0;
		}
	}
	return download->error != NULL;
}
#endif

int otarequest(const char *url)
{
#if ENABLE_SEND_POSTANDGET
	size_t length = strlen(url);
	if (length == 0 || length >= sizeof(((pczl_download_t *)0)->url) ||
		__atomic_test_and_set(&stageBusy, __ATOMIC_ACQUIRE))
		return -1;

	// http_client frees the request pointer, which is the first field.
	pczl_download_t *download = calloc(1, sizeof(*download));
	if (download) {
		memcpy(download->url, url, length + 1);
		download->stage.sector = download->sector;
		download->request.url = download->url;
		download->request.usercontext = download;
		download->request.data_callback = download_callback;
		download->request.method = HTTPCLIENT_GET;
		download->request.port = HTTP_PORT;
		download->request.timeout = 150000;
		download->request.flags = HTTPREQUEST_FLAG_FREE_SELFONDONE;
		download->request.client_data.response_buf = download->incoming;
		download->request.client_data.response_buf_len = sizeof(download->incoming);
		OTA_IncrementProgress(1);
		if (HTTPClient_Async_SendGeneric(&download->request) == 0)
			return 0;
		free(download);
		OTA_ResetProgress();
	}
	__atomic_clear(&stageBusy, __ATOMIC_RELEASE);
#endif
	return -1;
}
