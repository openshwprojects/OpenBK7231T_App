#include <string.h>

#include <components/system.h>
#include <driver/flash.h>
#include <driver/flash_partition.h>
#include <driver/otp.h>
#include <mbedtls/sha256.h>

#include "bk7236_factory.h"

// The stock layout and the QIO output use this same bootloader image.
static const uint8_t bootloaderSha256[32] = {
	0xa5, 0x47, 0x9d, 0x88, 0xbb, 0xa6, 0x0c, 0xec, 0x43, 0x7d, 0x02, 0x43, 0xe1, 0x98, 0xee, 0x22,
	0xa1, 0xc6, 0x23, 0xc2, 0x62, 0xdb, 0xf0, 0xb2, 0xd3, 0x7c, 0xe4, 0x30, 0x6e, 0x81, 0x1d, 0x63
};

// Cache the result for the running app. The permitted flash APIs cannot
// write the bootloader, and a UART install starts a fresh boot.
bool BK7236_StorageLayoutSupported(void)
{
	static int layout;
	int checked = __atomic_load_n(&layout, __ATOMIC_ACQUIRE);
	if (checked != 0)
		return checked > 0;
	if (!bk_flash_is_driver_inited())
		return false;
	if (bk_flash_get_current_total_size() != CONFIG_SYS_NET_PARTITION_OFFSET + CONFIG_SYS_NET_PARTITION_SIZE) {
		__atomic_store_n(&layout, -1, __ATOMIC_RELEASE);
		bk_printf("OpenBK7236: unsupported flash capacity; persistent storage and OTA disabled\r\n");
		return false;
	}

	uint8_t bytes[512];
	uint8_t digest[32];
	mbedtls_sha256_context hash;
	mbedtls_sha256_init(&hash);
	bool ok = mbedtls_sha256_starts(&hash, 0) == 0;
	for (uint32_t addr = 0; ok && addr < CONFIG_BOOTLOADER_PARTITION_SIZE; addr += sizeof(bytes)) {
		ok = bk_flash_read_bytes(addr, bytes, sizeof(bytes)) == BK_OK &&
			mbedtls_sha256_update(&hash, bytes, sizeof(bytes)) == 0;
	}
	ok = ok && mbedtls_sha256_finish(&hash, digest) == 0;
	mbedtls_sha256_free(&hash);
	if (!ok)
		return false;

	const bool matches = memcmp(digest, bootloaderSha256, sizeof(digest)) == 0;
	__atomic_store_n(&layout, matches ? 1 : -1, __ATOMIC_RELEASE);
	if (!matches)
		bk_printf("OpenBK7236: unsupported bootloader; persistent storage and OTA disabled\r\n");
	return matches;
}


// Preserve the SDK's usual MAC sources first. Tuya T3 factory RF data can
// also carry the base MAC in the calibration TLV at sector offset 0x24.
int __real_manual_cal_get_macaddr_from_flash(uint8_t *mac);

int __wrap_manual_cal_get_macaddr_from_flash(uint8_t *mac)
{
	static const uint8_t rfMagic[] = { 'T', 'L', 'V', 0 };
	static const uint8_t macRecord[] = { 0x02, 0x11, 0x11, 0x11, 6, 0, 0, 0 };
	static const uint8_t zeroMac[6] = { 0 };
	enum { MAC_RECORD_OFFSET = 0x1c, MAC_VALUE_OFFSET = 0x24, MAC_LENGTH = 6 };
	uint8_t rfHeader[MAC_VALUE_OFFSET + MAC_LENGTH];
	const uint8_t *factoryMac = rfHeader + MAC_VALUE_OFFSET;

	if (__real_manual_cal_get_macaddr_from_flash(mac))
		return 1;

	if (bk_flash_partition_read(BK_PARTITION_SYS_RF, rfHeader, 0, sizeof(rfHeader)) != BK_OK ||
		memcmp(rfHeader, rfMagic, sizeof(rfMagic)) != 0 ||
		memcmp(rfHeader + MAC_RECORD_OFFSET, macRecord, sizeof(macRecord)) != 0 ||
		(factoryMac[0] & 1) != 0 || memcmp(factoryMac, zeroMac, MAC_LENGTH) == 0)
		return 0;

	memcpy(mac, factoryMac, MAC_LENGTH);
	bk_printf("OpenBK7236: base MAC from factory RF TLV\r\n");
	return 1;
}

// Allow only EasyFlash and LittleFS through the SDK's generic flash APIs.
bk_err_t __real_bk_flash_write_bytes(uint32_t address, const uint8_t *buffer, uint32_t size);
bk_err_t __real_bk_flash_erase_sector(uint32_t address);

static bool in_partition(uint32_t address, uint32_t size, uint32_t start, uint32_t length)
{
	return size && address >= start && address - start < length &&
		size <= length - (address - start);
}

static bool writable_storage(uint32_t address, uint32_t size)
{
	return (in_partition(address, size, CONFIG_OBK_LFS_PARTITION_OFFSET, CONFIG_OBK_LFS_PARTITION_SIZE) ||
		in_partition(address, size, CONFIG_EASYFLASH_PARTITION_OFFSET, CONFIG_EASYFLASH_PARTITION_SIZE)) &&
		BK7236_StorageLayoutSupported();
}

bk_err_t __wrap_bk_flash_write_bytes(uint32_t address, const uint8_t *buffer, uint32_t size)
{
	return writable_storage(address, size) ? __real_bk_flash_write_bytes(address, buffer, size) : BK_ERR_NOT_SUPPORT;
}

bk_err_t __wrap_bk_flash_erase_page(uint32_t address)
{
	return BK_ERR_NOT_SUPPORT;
}

bk_err_t __wrap_bk_flash_erase_sector(uint32_t address)
{
	return address % 4096 == 0 && writable_storage(address, 4096) ? __real_bk_flash_erase_sector(address) : BK_ERR_NOT_SUPPORT;
}

bk_err_t __wrap_bk_flash_erase_32k(uint32_t address)
{
	return BK_ERR_NOT_SUPPORT;
}

bk_err_t __wrap_bk_flash_erase_block(uint32_t address)
{
	return BK_ERR_NOT_SUPPORT;
}

bk_err_t __wrap_bk_flash_erase_fast(uint32_t address, uint32_t size)
{
	return BK_ERR_NOT_SUPPORT;
}

// Leave factory OTP intact when running on an existing module.
bk_err_t __wrap_bk_otp_apb_update(otp1_id_t item, uint8_t *buffer, uint32_t size)
{
	return BK_ERR_NOT_SUPPORT;
}

bk_err_t __wrap_bk_otp_ahb_update(otp2_id_t item, uint8_t *buffer, uint32_t size)
{
	return BK_ERR_NOT_SUPPORT;
}
