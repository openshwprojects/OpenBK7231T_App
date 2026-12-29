#ifdef PLATFORM_RDA5981

#include "../../new_pins.h"
#include "../../new_cfg.h"
#include "../../logging/logging.h"
#include "../hal_uart.h"
#include "serial_api.h"
#include "pinmap.h"

#define UART0_RX	PA_0
#define UART0_TX	PA_1
#define UART1_RX	PB_1
#define UART1_TX	PB_2
#define UART1_1_RX	PD_2
#define UART1_1_TX	PD_3
#define UART1_1_RTS	PD_1
#define UART1_1_CTS	PD_0

serial_t sobj;
static bool isInitialized;

static void uart_cb(uint32_t id, SerialIrq event)
{
	if(event != RxIrq)
		return;

	serial_t* obj = (void*)id;
	uint8_t c = (uint8_t)serial_getc(obj);
	UART_AppendByteToReceiveRingBuffer(c);
}

void HAL_UART_SendByte(byte b)
{
	if(!isInitialized)
		return;

	// Check LSR THRE bit (0x20) directly instead of serial_writable(), which can falsely report TX stuck via FSR
	volatile unsigned int guard = 2000000;
	while(!(sobj.uart->LSR & 0x20) && guard) guard--;
	if(guard == 0)
	{
		static int reported = 0;
		if(reported < 5)
		{
			reported++;
			ADDLOG_ERROR(LOG_FEATURE_DRV, "UART TX stuck, byte dropped; idx=%i FSR=%08X LSR=%08X MCR=%08X LCR=%08X FCR=%08X DLL=%02X DLH=%02X",
				(int)sobj.index, (unsigned)sobj.uart->FSR, (unsigned)sobj.uart->LSR, (unsigned)sobj.uart->MCR,
				(unsigned)sobj.uart->LCR, (unsigned)sobj.uart->FCR, (unsigned)sobj.uart->DLL, (unsigned)sobj.uart->DLH);
		}
		return;
	}
	sobj.uart->THR = b;
}

int HAL_UART_Init(int baud, int parity, bool hwflowc, int txOverride, int rxOverride)
{
	if(isInitialized)
	{
		serial_free(&sobj);
	}

	PinName tx = UART0_TX, rx = UART0_RX;
	if(CFG_HasFlag(OBK_FLAG_USE_SECONDARY_UART))
	{
		// Detach default console pins (PD_2/PD_3) from UART1 IOMUX so PB_1/PB_2 work without RX contention
		pin_function(UART1_1_RX, 0);
		pin_function(UART1_1_TX, 0);
		tx = UART1_TX;
		rx = UART1_RX;
	}

	if(hwflowc)
	{
		tx = UART1_1_TX;
		rx = UART1_1_RX;
	}

	serial_init(&sobj, tx, rx);
	serial_baud(&sobj, baud);
	serial_format(&sobj, 8, parity, 1);

	if(hwflowc)
	{
		serial_set_flow_control(&sobj, FlowControlRTSCTS, UART1_1_RTS, UART1_1_CTS);
	}
	else
	{
		serial_set_flow_control(&sobj, FlowControlNone, NC, NC);
		sobj.uart->MCR = 0x00000000;
	}

	serial_irq_handler(&sobj, uart_cb, (uint32_t)&sobj);
	serial_irq_set(&sobj, RxIrq, 1);

	isInitialized = true;
	return 1;
}

#endif
