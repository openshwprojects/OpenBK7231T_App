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

// UART1 function numbers from the SDK's PinMap_UART_RX and PinMap_UART_TX.
#define UART1_FUNC_PB 5
#define UART1_FUNC_PD 2

serial_t sobj;
static bool isInitialized;

// Match the SDK's pin_function() layout. Leave GPIO, SPI and PWM alone.
static void detach_uart1_pin(PinName pin, uint32_t uartFunction)
{
	uint32_t mux = RDA_PINCFG->IOMUXCTRL[pin >> PORT_SHIFT];
	unsigned int shift = (pin & 0xff) * 3;
	if(((mux >> shift) & 7U) == uartFunction)
		pin_function(pin, 0);
}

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

	// RDA serial_writable() returns nonzero while the TX FIFO is full (FSR bit 19).
	// Mirror serial_putc() with a bounded wait instead of polling a second time.
	unsigned int guard = 2000000;
	while(serial_writable(&sobj))
	{
		if(--guard == 0)
		{
			// Direct logging uses UART0, which may itself be stalled.
			static int reported = 0;
			if(sobj.uart == RDA_UART1 && reported < 5)
			{
				reported++;
				ADDLOG_ERROR(LOG_FEATURE_DRV, "UART1 TX FIFO full, byte dropped (FSR=%08X)", (unsigned)sobj.uart->FSR);
			}
			return;
		}
	}
	sobj.uart->THR = b;
}

int HAL_UART_Init(int baud, int parity, bool hwflowc, int txOverride, int rxOverride)
{
	if(isInitialized)
	{
		isInitialized = false;
		// Both the API and flow control can hold the old RX interrupt enabled.
		if(sobj.uart == RDA_UART1)
			serial_set_flow_control(&sobj, FlowControlNone, NC, NC);
		serial_irq_set(&sobj, RxIrq, 0);
		serial_free(&sobj);
	}

	PinName tx = UART0_TX, rx = UART0_RX;
	if(hwflowc)
	{
		detach_uart1_pin(UART1_RX, UART1_FUNC_PB);
		detach_uart1_pin(UART1_TX, UART1_FUNC_PB);
		tx = UART1_1_TX;
		rx = UART1_1_RX;
	}
	else if(CFG_HasFlag(OBK_FLAG_USE_SECONDARY_UART))
	{
		detach_uart1_pin(UART1_1_RX, UART1_FUNC_PD);
		detach_uart1_pin(UART1_1_TX, UART1_FUNC_PD);
		tx = UART1_TX;
		rx = UART1_RX;
	}

	serial_init(&sobj, tx, rx);
	serial_baud(&sobj, baud);
	serial_format(&sobj, 8, parity, 1);

	if(hwflowc)
	{
		serial_set_flow_control(&sobj, FlowControlRTSCTS, UART1_1_RTS, UART1_1_CTS);
	}

	serial_irq_handler(&sobj, uart_cb, (uint32_t)&sobj);
	serial_irq_set(&sobj, RxIrq, 1);

	isInitialized = true;
	return 1;
}

#endif

