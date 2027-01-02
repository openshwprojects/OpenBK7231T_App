#if PLATFORM_RDA5981

#include "../hal_flashConfig.h"
#include <easyflash.h>

static int g_easyFlash_Ready = 0;
void InitEasyFlashIfNeeded()
{
	if(g_easyFlash_Ready == 0)
	{
		g_easyFlash_Ready = easyflash_init() == EF_NO_ERR;
	}
}

int HAL_Configuration_ReadConfigMemory(void* target, int dataLen)
{
	InitEasyFlashIfNeeded();
	if (!g_easyFlash_Ready) return -1;
	return ef_get_env_blob("ObkCfg", target, dataLen, NULL);
}

int HAL_Configuration_SaveConfigMemory(void* src, int dataLen)
{
	InitEasyFlashIfNeeded();
	return g_easyFlash_Ready && ef_set_env_blob("ObkCfg", src, dataLen) == EF_NO_ERR;
}

#endif // PLATFORM_RDA5981
