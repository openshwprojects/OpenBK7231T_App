
/*****************************************************************************
* Implements littlefs in the area used for OTA upgrades
* this means that OTA will always wipe the filesystem
* so we may implement a FS backup and restore around the OTA function.
*
* but, this does have the advantage that we can have >512k of FS space
*
*****************************************************************************/

#ifndef __OUR_LFS_H__
#define __OUR_LFS_H__


#include "../obk_config.h"

// we need that even if LFS is disabled

#if ENABLE_LFS_SPI

#define LFS_BLOCKS_START 0x0
#define LFS_BLOCKS_START_MIN 0x0
#define LFS_BLOCKS_END 0x200000

#elif WINDOWS

// start 0x1000 after OTA addr
#define LFS_BLOCKS_START 0x133000
#define LFS_BLOCKS_START_MIN 0x133000

// end of OTA flash
#define LFS_BLOCKS_END 0x1B3000
// 512k MAX - i.e. no more that 0x80000
// 0x8000 = 32k
#define LFS_BLOCKS_MIN_LEN 0x4000
#define LFS_BLOCKS_MAX_LEN 0x80000
#define LFS_BLOCKS_DEFAULT_LEN 0x8000

#define LFS_BLOCK_SIZE 0x1000

#elif PLATFORM_BK7231T

// start 0x1000 after OTA addr
#define LFS_BLOCKS_START 0x133000
#define LFS_BLOCKS_START_MIN 0x133000
// end of OTA flash
#define LFS_BLOCKS_END 0x1B3000
#elif PLATFORM_BK7231N
// start 0x1000 after OTA addr
#define LFS_BLOCKS_START 0x12B000
#define LFS_BLOCKS_START_MIN 0x12B000
// end of OTA flash
#define LFS_BLOCKS_END 0x1D0000

#elif PLATFORM_BK7238
// LittleFS lives inside the OTA partition, 0x1000 after its start, so its
// bounds follow the partition table the SDK was built with (sys_config.h):
// OTA is 0x132000-0x1E0000 on the 2 MB table, 0x286000-0x3E0000 on the 4 MB one.
#include "sys_config.h"
#if CFG_FLASH_SELECTION_TYPE == FLASH_SELECTION_TYPE_4M
#define LFS_BLOCKS_START 0x287000
#define LFS_BLOCKS_START_MIN 0x287000
#define LFS_BLOCKS_END 0x3E0000
#else
#define LFS_BLOCKS_START 0x133000
#define LFS_BLOCKS_START_MIN 0x133000
#define LFS_BLOCKS_END 0x1E0000
#endif

#elif PLATFORM_BK7252N
// start 0x1000 after OTA addr
#define LFS_BLOCKS_START 0x133000
#define LFS_BLOCKS_START_MIN 0x133000
// end of OTA flash
#define LFS_BLOCKS_END 0x1E0000

#elif PLATFORM_BL602 || PLATFORM_BL_NEW

#define LFS_BLOCKS_START 0x0
#define LFS_BLOCKS_START_MIN 0x0
#define LFS_BLOCKS_END 0x80000000
#define LFS_BLOCKS_MAX_LEN 0x80000000

#elif PLATFORM_LN882H || PLATFORM_LN8825
// start0x1000 after OTA addr (OTA, start_addr: 0x00133000, size_KB: 0x000AA000)
// (OTA, start_addr: 0x00133000, size_KB: 0x000AA000)
// --> OTA-start + 0x1000 = 0x00133000 + 0x1000 = 0x00134000
// --> OTA-end = 0x00133000 +  0x000AA000 = 0x001DD000
#define LFS_BLOCKS_START 0x00134000
#define LFS_BLOCKS_START_MIN 0x00134000
// end media partition
#define LFS_BLOCKS_END 0x001DD000

#elif PLATFORM_ESPIDF || PLATFORM_ESP8266

#define LFS_BLOCKS_START 0x0
#define LFS_BLOCKS_START_MIN 0x0
#define LFS_BLOCKS_END 0x80000000
#define LFS_BLOCKS_MAX_LEN 0x80000000

#elif PLATFORM_TR6260

#define LFS_BLOCKS_START 0xA3000
#define LFS_BLOCKS_START_MIN 0xA3000
#define LFS_BLOCKS_END 0xF6000

#elif PLATFORM_RTL87X0C

#define LFS_BLOCKS_START 0x1D0000
#define LFS_BLOCKS_START_MIN 0x1D0000
#define LFS_BLOCKS_END LFS_BLOCKS_START + 0x20000

#elif PLATFORM_RTL8710B

#define LFS_BLOCKS_START 0x19D000
#define LFS_BLOCKS_START_MIN 0x19D000
#define LFS_BLOCKS_END 0x1E0000

#elif PLATFORM_RTL8710A

#define LFS_BLOCKS_START 0x300000
#define LFS_BLOCKS_START_MIN 0x300000
#define LFS_BLOCKS_END 0x380000

#elif PLATFORM_RTL8720D

#define LFS_BLOCKS_START 0x3C6000
#define LFS_BLOCKS_START_MIN 0x3C6000
#define LFS_BLOCKS_END 0x80000000
#define LFS_BLOCKS_MAX_LEN 0x80000000

#elif PLATFORM_REALTEK_NEW

#define LFS_BLOCKS_START 0x1F0000
#define LFS_BLOCKS_START_MIN 0x1F0000
#define LFS_BLOCKS_END 0x80000000
#define LFS_BLOCKS_MAX_LEN 0x80000000

#elif PLATFORM_ECR6600

#define LFS_BLOCKS_START 0x1D5000
#define LFS_BLOCKS_START_MIN 0x1D5000
#define LFS_BLOCKS_END 0x1D5000 + 0x22000

#elif PLATFORM_W600

#define LFS_BLOCKS_START 0xE8000
#define LFS_BLOCKS_START_MIN 0xE8000
#define LFS_BLOCKS_END 0xF0000

#elif PLATFORM_W800

// tuya config offset
#define LFS_BLOCKS_START 0x1C0000
#define LFS_BLOCKS_START_MIN 0x1C0000
#define LFS_BLOCKS_END 0x1DB000

#elif PLATFORM_XR809

#define LFS_BLOCKS_START 0x1F0000
#define LFS_BLOCKS_START_MIN 0x1F0000
#define LFS_BLOCKS_END 0x200000

#elif PLATFORM_XR806

#define LFS_BLOCKS_START 0x1C8000
#define LFS_BLOCKS_START_MIN 0x1C8000
#define LFS_BLOCKS_END 0x1F0000

#elif PLATFORM_XR872

#define LFS_BLOCKS_START 0xF7000
#define LFS_BLOCKS_START_MIN 0xF7000
#define LFS_BLOCKS_END 0xFF000

#elif PLATFORM_TXW81X

#define LFS_BLOCKS_START 0xF5000
#define LFS_BLOCKS_START_MIN 0xF5000
#define LFS_BLOCKS_END 0x100000

#elif PLATFORM_RDA5981

#define LFS_BLOCKS_START 0xE0000
#define LFS_BLOCKS_START_MIN 0xE0000
#define LFS_BLOCKS_END 0xF4000

#elif PLATFORM_GD32VW553

#include "config_gdm32.h"
#define LFS_BLOCKS_START RE_IMG_1_END
#define LFS_BLOCKS_START_MIN RE_IMG_1_END
#define LFS_BLOCKS_END RE_NVDS_DATA_OFFSET - 0x1000

#elif PLATFORM_BK7236

#include <partitions.h>
#define LFS_BLOCKS_START CONFIG_OBK_LFS_PARTITION_OFFSET
#define LFS_BLOCKS_START_MIN LFS_BLOCKS_START
#define LFS_BLOCKS_END (LFS_BLOCKS_START + CONFIG_OBK_LFS_PARTITION_SIZE)
#define LFS_BLOCKS_MIN_LEN CONFIG_OBK_LFS_PARTITION_SIZE
#define LFS_BLOCKS_DEFAULT_LEN CONFIG_OBK_LFS_PARTITION_SIZE

#elif PLATFORM_ARMINO

#define LFS_BLOCKS_START 0
#define LFS_BLOCKS_START_MIN 0
#define LFS_BLOCKS_END 0x3FE000
#define LFS_BLOCKS_MAX_LEN 0x100000

#elif PLATFORM_RTL8196C

#define LFS_BLOCKS_START 0x10000
#define LFS_BLOCKS_START_MIN 0x10000
#define LFS_BLOCKS_END 0x70000

#elif PLATFORM_MT7687

#include "flash_map.h"
#define LFS_BLOCKS_START FOTA_BASE
#define LFS_BLOCKS_START_MIN FOTA_BASE
#define LFS_BLOCKS_END FOTA_BASE + FOTA_LENGTH

#else
// TODO
// start 0x1000 after OTA addr
#define LFS_BLOCKS_START 0x12B000
#define LFS_BLOCKS_START_MIN 0x12B000
// end of OTA flash
#define LFS_BLOCKS_END 0x1AB000
#endif

#if ENABLE_LITTLEFS

#if PLATFORM_REALTEK_NEW
#include "littlefs_adapter.h"
#else
#include "lfs.h"
#endif

// 512k MAX - i.e. no more that 0x80000
// 0x8000 = 32k
#ifndef LFS_BLOCKS_MIN_LEN
#define LFS_BLOCKS_MIN_LEN 0x4000
#endif
#ifndef LFS_BLOCKS_MAX_LEN
#define LFS_BLOCKS_MAX_LEN (LFS_BLOCKS_END - LFS_BLOCKS_START)
#endif
#ifndef LFS_BLOCKS_DEFAULT_LEN
#define LFS_BLOCKS_DEFAULT_LEN 0x8000
#endif

#define LFS_BLOCK_SIZE 0x1000


extern int boot_count;
extern lfs_t lfs;
extern lfs_file_t file;
extern uint32_t LFS_Start;

void LFSAddCmds();
void init_lfs(int create);
void release_lfs();
int lfs_present();
#if PLATFORM_RTL8196C
#include "../hal/rtl8196c/hal_vfs_rtl8196c.h"
#endif
#endif
#endif
