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

// RDA5981 IOMUX register bitfield definitions for PD_2 / PD_3 (Port D -> group 3, func 1 = UART1)
//#define RDA_IOMUX_FUNC_MASK     0x7UL
//#define RDA_IOMUX_PD2_SHIFT     6
//#define RDA_IOMUX_PD3_SHIFT     9
//#define RDA_IOMUX_FUNC_UART1    1UL

// RDA5981 IOMUXCTRL bitfield definitions for PD_2 / PD_3 (func 1 = UART1)
#define RDA_IOMUX_FUNC_MASK     0x7UL
#define RDA_IOMUX_PD2_SHIFT     23
#define RDA_IOMUX_PD3_SHIFT     26
#define RDA_IOMUX_FUNC_UART1    1UL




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

	// In RDA SDK, serial_writable() returns the TX FIFO full bit (inverted semantics),
	// while serial_putc() already polls for FIFO space internally.
	// Guard against indefinite hang if TX FIFO stays full (FSR bit 24: TXFIFO_FULL).
	volatile unsigned int guard = 2000000;
	while((sobj.uart->FSR & (1UL << 24)) && guard) guard--;
	if(guard == 0)
	{
		static int reported = 0;
		if(reported < 5)
		{
			reported++;
			ADDLOG_ERROR(LOG_FEATURE_DRV, "UART TX stuck, byte dropped; idx=%i FSR=%08X LSR=%08X MCR=%08X LCR=%08X FCR=%08X",
				(int)sobj.index, (unsigned)sobj.uart->FSR, (unsigned)sobj.uart->LSR, (unsigned)sobj.uart->MCR,
				(unsigned)sobj.uart->LCR, (unsigned)sobj.uart->FCR);
		}
		return;
	}
	serial_putc(&sobj, b);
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
		// Detach PD_2/PD_3 only if currently muxed to UART1 (func 1), leaving PWM/SPI untouched
		uint32_t iomux_d = RDA_GPIO->IOMUXCTRL3;
		if(((iomux_d >> RDA_IOMUX_PD2_SHIFT) & RDA_IOMUX_FUNC_MASK) == RDA_IOMUX_FUNC_UART1)
		{
			pin_function(UART1_1_RX, 0);
		}
		if(((iomux_d >> RDA_IOMUX_PD3_SHIFT) & RDA_IOMUX_FUNC_MASK) == RDA_IOMUX_FUNC_UART1)
		{
			pin_function(UART1_1_TX, 0);
		}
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
	}

	serial_irq_handler(&sobj, uart_cb, (uint32_t)&sobj);
	serial_irq_set(&sobj, RxIrq, 1);

	isInitialized = true;
	return 1;
}

#endif

