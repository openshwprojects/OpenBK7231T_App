#if PLATFORM_RDA5981

#include <stdio.h>
#include "rda5981.h"
#include "FreeRTOS.h"
#include "task.h"
#include <string.h>
#include "soc_init.h"
#include "trng_api.h"
#include "rda59xx_daemon.h"
#include "rda5981_sys_data.h"
#include "rda_flash.h"

void HAL_RDA5981_LoadMac(void);
void Main_Init(void);
void Main_OnEverySecond(void);
uint8_t macaddr[6];

extern void InitEasyFlashIfNeeded();
void obk_task(void *arg)
{
    /* EasyFlash needs its recursive mutex. Resolve the station address
       after scheduler startup but before either Wi-Fi interface starts. */
    InitEasyFlashIfNeeded();
    HAL_RDA5981_LoadMac();
    printf("RDA5981 FreeRTOS: starting Wi-Fi, free heap %lu\r\n",
           (unsigned long)xPortGetFreeHeapSize());
    if (rda59xx_wifi_init() != 0)
        vAssertCalled(__FILE__, __LINE__);
    printf("RDA5981 FreeRTOS: starting OpenBeken, free heap %lu\r\n",
           (unsigned long)xPortGetFreeHeapSize());
    Main_Init();
    TickType_t last = xTaskGetTickCount();
    for (;;) {
        vTaskDelayUntil(&last, pdMS_TO_TICKS(1000));
        /* Skip missed periods after a late wake. OBK uses uptime for elapsed time. */
        last = xTaskGetTickCount();
        Main_OnEverySecond();
    }
}

void entry_main(void)
{
    rda_soc_init();
    vPortInitialiseBlocks();
    NVIC_SetPriorityGrouping(0);
    rda5981_detect_flash_size();
    if (rda5981_flash_read_mac_addr(macaddr) || (macaddr[0] & 1) ||
        !memcmp(macaddr, (uint8_t[6]){0}, 6)) {
        /* Fallback for a blank module even if EasyFlash is unavailable. */
        rda_get_random_bytes(macaddr, sizeof macaddr);
        macaddr[0] = (macaddr[0] & 0xfe) | 2;
    }
    if (xTaskCreate(obk_task, "OpenBeken", 1536, NULL, 15, NULL) != pdPASS)
        vAssertCalled(__FILE__, __LINE__);
    printf("RDA5981 FreeRTOS: starting scheduler\r\n");
    vTaskStartScheduler();
    vAssertCalled(__FILE__, __LINE__);
}

void vAssertCalled(const char* pcFile, unsigned long ulLine)
{
    printf("Assert failed in %s at line %lu\n", pcFile, ulLine);
    taskDISABLE_INTERRUPTS(); // or taskENTER_CRITICAL();
    for(;; ); // Halt the system for a debugger
}

void vApplicationStackOverflowHook(TaskHandle_t xTask, char* pcTaskName)
{
    printf("Stack overflow: %s\n", pcTaskName);
    while(1);
}

void vApplicationMallocFailedHook(void)
{
    printf("vApplicationMallocFailedHook\n");
}

#endif
