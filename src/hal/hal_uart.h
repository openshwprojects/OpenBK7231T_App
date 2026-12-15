#include "../new_common.h"
#include "../driver/drv_uart.h"

#if PLATFORM_BEKEN || PLATFORM_ARMINO
#define UART_2_UARTS_CONCURRENT
#endif

#ifdef UART_2_UARTS_CONCURRENT
void HAL_UART_SendByteEx(int auartindex, byte b);

int HAL_UART_InitEx(int auartindex, int baud, int parity, bool hwflowc, int txOverride, int rxOverride);
#else
void HAL_UART_SendByte(byte b);

int HAL_UART_Init(int baud, int parity, bool hwflowc, int txOverride, int rxOverride);
#endif

#if PLATFORM_BL602
// Command lines typed on the log UART,
// read apart from the driver receive buffer.
void HAL_UART_StartCommandConsole(void);
void HAL_UART_RunCommandConsole(void);
#endif
