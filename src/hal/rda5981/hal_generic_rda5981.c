#if PLATFORM_RDA5981

#include "../hal_generic.h"
#include "../hal_ota.h"
#include <string.h>
#include <easyflash.h>
#include "rda5981.h"
#include "rda_ccfg_api.h"
#include "rda_flash.h"

void HAL_RebootModule(void)
{
	// Match RDA's hal_reboot and Mbed rda_sys_softreset. Restore the boot
	// clocks and reset the MAC before returning control to the ROM.
	__disable_irq();
	rda_ccfg_ckrst();
	rda_ccfg_perrst();
	__DSB();
	SCB->AIRCR = (0x5FAUL << SCB_AIRCR_VECTKEY_Pos) |
		(SCB->AIRCR & SCB_AIRCR_PRIGROUP_Msk) | SCB_AIRCR_VECTRESET_Msk;
	__DSB();
	for (;;) __NOP();
}

void HAL_Delay_us(int us)
{
	CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
	DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
	while (us > 0) {
		unsigned int interval = us > 1000 ? 1000 : us;
		uint32_t cycles = interval * (SystemCoreClock / 1000000U);
		uint32_t start = DWT->CYCCNT;
		while ((uint32_t)(DWT->CYCCNT - start) < cycles) {}
		us -= interval;
	}
}

void HAL_Configure_WDT(void)
{
	rda_ccfg_wdt_en();
	RDA_WDT->WDTCFG = (RDA_WDT->WDTCFG & ~(15U << 11)) | (10U << 11);
	RDA_WDT->WDTCFG |= 1U << 9;
}

void HAL_Run_WDT(void)
{
	RDA_WDT->WDTCFG |= 1U << 10;
}

int HAL_FlashRead(char *data, int len, int addr)
{
	return rda5981_read_flash(addr, data, len);
}

int HAL_FlashWrite(const void *src, unsigned int len, unsigned int addr)
{
	const unsigned char* data = src;
	uint32_t page[64], check[64];
	if(!data) return -1;
	while(len)
	{
		unsigned int offset = addr % sizeof(page);
		unsigned int base = addr - offset;
		unsigned int n = sizeof(page) - offset;
		if(n > len) n = len;
		if(rda5981_read_flash(base, (char*)page, sizeof(page))) return -1;
		// EasyFlash advances status bits with masks such as 0x7f then
		// 0xbf. NOR programming leaves previously cleared bits at zero.
		for(unsigned int i = 0; i < n; ++i)
			((unsigned char*)page)[offset + i] &= data[i];
		if(rda5981_write_flash(base, (char*)page, sizeof(page)) ||
			rda5981_read_flash(base, (char*)check, sizeof(check)) ||
			memcmp(page, check, sizeof(page))) return -1;
		addr += n;
		data += n;
		len -= n;
	}
	return 0;
}

int HAL_FlashEraseSector(unsigned int addr)
{
	return rda5981_erase_flash(addr, EF_ERASE_MIN_SIZE);
}

#endif
