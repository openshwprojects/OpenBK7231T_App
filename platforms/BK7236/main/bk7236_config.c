#include <string.h>

#include <components/system.h>
#include <driver/flash.h>
#include <driver/flash_partition.h>
#include "../../../src/hal/hal_flashConfig.h"

#include <mbedtls/sha256.h>

#include "bk7236_factory.h"

#define CONFIG_RECORD_MAGIC UINT32_C(0x364B424F)

enum { CONFIG_SLOT_SIZE = 4096 };

typedef struct {
	uint32_t magic;
	uint32_t sequence;
	uint32_t length;
	uint8_t digest[32];
} config_record_t;

_Static_assert(CONFIG_OBK_CONFIG_PARTITION_SIZE == 2 * CONFIG_SLOT_SIZE,
	"BK7236 configuration must have exactly two slots");

bk_err_t __real_bk_flash_erase_sector(uint32_t address);
bk_err_t __real_bk_flash_write_bytes(uint32_t address, const uint8_t *buffer, uint32_t size);

static int activeSlot = -1;
static uint32_t sequence;
static bool saving;

static uint32_t slot_address(int slot)
{
	return CONFIG_OBK_CONFIG_PARTITION_OFFSET + slot * CONFIG_SLOT_SIZE;
}

static bool config_digest(const config_record_t *record, const void *data, uint8_t *digest)
{
	mbedtls_sha256_context ctx;
	mbedtls_sha256_init(&ctx);
	bool ok = mbedtls_sha256_starts(&ctx, 0) == 0 &&
		mbedtls_sha256_update(&ctx, (const uint8_t *)&record->sequence, sizeof(record->sequence)) == 0 &&
		mbedtls_sha256_update(&ctx, (const uint8_t *)&record->length, sizeof(record->length)) == 0 &&
		mbedtls_sha256_update(&ctx, data, record->length) == 0 &&
		mbedtls_sha256_finish(&ctx, digest) == 0;
	mbedtls_sha256_free(&ctx);
	return ok;
}

static bool read_slot(int slot, const config_record_t *record, void *target, int dataLen)
{
	uint8_t digest[32];
	return record->magic == CONFIG_RECORD_MAGIC && record->length == (uint32_t)dataLen &&
		bk_flash_read_bytes(slot_address(slot) + sizeof(*record), target, dataLen) == BK_OK &&
		config_digest(record, target, digest) && memcmp(record->digest, digest, sizeof(digest)) == 0;
}

int HAL_Configuration_ReadConfigMemory(void *target, int dataLen)
{
	config_record_t records[2] = { 0 };
	if (dataLen <= 0 || (size_t)dataLen > CONFIG_SLOT_SIZE - sizeof(records[0]))
		return 0;
	if (!BK7236_StorageLayoutSupported()) {
		memset(target, 0xff, dataLen);
		return dataLen;
	}

	for (int slot = 0; slot < 2; slot++) {
		if (bk_flash_read_bytes(slot_address(slot), (uint8_t *)&records[slot], sizeof(records[slot])) != BK_OK)
			return 0;
	}
	uint32_t distance = records[1].sequence - records[0].sequence;
	int first = records[1].magic == CONFIG_RECORD_MAGIC &&
		(records[0].magic != CONFIG_RECORD_MAGIC || (distance && distance < UINT32_C(0x80000000)));
	for (int attempt = 0; attempt < 2; attempt++) {
		int slot = first ^ attempt;
		if (read_slot(slot, &records[slot], target, dataLen)) {
			activeSlot = slot;
			sequence = records[slot].sequence;
			bk_printf("OpenBK7236 config loaded from slot %d\r\n", slot);
			return dataLen;
		}
	}
	memset(target, 0xff, dataLen);
	return dataLen;
}

static bool program_slot(int slot, const config_record_t *record, const uint8_t *data)
{
	uint32_t address = slot_address(slot);
	uint8_t part[128];
	config_record_t check;
	if (__real_bk_flash_erase_sector(address) != BK_OK ||
		__real_bk_flash_write_bytes(address + sizeof(*record), data, record->length) != BK_OK)
		return false;

	for (uint32_t offset = 0; offset < record->length; offset += sizeof(part)) {
		size_t size = record->length - offset;
		if (size > sizeof(part))
			size = sizeof(part);
		if (bk_flash_read_bytes(address + sizeof(*record) + offset, part, size) != BK_OK ||
			memcmp(part, data + offset, size) != 0)
			return false;
	}

	// The valid marker is programmed after verifying the payload and metadata.
	return __real_bk_flash_write_bytes(address + sizeof(record->magic),
			(const uint8_t *)record + sizeof(record->magic), sizeof(*record) - sizeof(record->magic)) == BK_OK &&
		bk_flash_read_bytes(address, (uint8_t *)&check, sizeof(check)) == BK_OK &&
		check.magic == UINT32_MAX &&
		memcmp(&check.sequence, &record->sequence, sizeof(check) - sizeof(check.magic)) == 0 &&
		__real_bk_flash_write_bytes(address, (const uint8_t *)&record->magic, sizeof(record->magic)) == BK_OK &&
		bk_flash_read_bytes(address, (uint8_t *)&check, sizeof(check)) == BK_OK &&
		memcmp(&check, record, sizeof(check)) == 0;
}

int HAL_Configuration_SaveConfigMemory(void *src, int dataLen)
{
	config_record_t record = {
		.magic = CONFIG_RECORD_MAGIC,
		.length = dataLen
	};
	if (dataLen <= 0 || (size_t)dataLen > CONFIG_SLOT_SIZE - sizeof(record) ||
		!BK7236_StorageLayoutSupported() || __atomic_test_and_set(&saving, __ATOMIC_ACQUIRE))
		return 0;

	// The config caller owns this snapshot until the save returns.
	record.sequence = sequence + 1;

	int slot = activeSlot == 0 ? 1 : 0;
	flash_protect_type_t protection = bk_flash_get_protect_type();
	bool ok = config_digest(&record, src, record.digest);
	if (ok && (protection == FLASH_PROTECT_NONE || bk_flash_set_protect_type(FLASH_PROTECT_NONE) == BK_OK)) {
		ok = program_slot(slot, &record, src);
		if (protection != FLASH_PROTECT_NONE && bk_flash_set_protect_type(protection) != BK_OK)
			bk_printf("OpenBK7236 config: flash protection restore failed\r\n");
	} else {
		ok = false;
	}
	if (ok) {
		activeSlot = slot;
		sequence = record.sequence;
		bk_printf("OpenBK7236 config saved in slot %d\r\n", slot);
	}
	__atomic_clear(&saving, __ATOMIC_RELEASE);
	return ok ? dataLen : 0;
}
