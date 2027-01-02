#if PLATFORM_RDA5981

#include "../../new_pins.h"
#include "../../new_cfg.h"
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

// Function numbers from the SDK's UART1 pin maps.
#define UART1_FUNC_PB 5
#define UART1_FUNC_PD 2

static serial_t sobj;
static volatile bool isInitialized;
static bool hadFlow;

static void detach_uart1_pin(PinName pin, unsigned int function)
{
	unsigned int shift = (pin & 0xffU) * 3;
	uint32_t mux = RDA_PINCFG->IOMUXCTRL[pin >> PORT_SHIFT];
	if (((mux >> shift) & 7U) == function)
		pin_function(pin, 0);
}

static void uart_cb(uint32_t id, SerialIrq event)
{
	serial_t *obj = (serial_t *)id;
	if (!isInitialized || event != RxIrq || !serial_readable(obj))
		return;

	// UART_TCP enables interrupts before allocating its ring. Drain the
	// FIFO without triggering the ring's lazy allocation in an ISR.
	byte c = (byte)obj->uart->RBR;
	if (UART_GetReceiveRingBufferSize() > 0)
		UART_AppendByteToReceiveRingBuffer(c);
}

void HAL_UART_SendByte(byte b)
{
	if (!isInitialized)
		return;

	// The RDA API returns nonzero while blocked. Avoid serial_putc's
	// second, unbounded wait after space becomes available.
	unsigned int guard = 2000000;
	while (serial_writable(&sobj)) {
		// Logging here can block on a stalled UART0, even for UART1.
		if (--guard == 0)
			return;
	}
	sobj.uart->THR = b;
}

int HAL_UART_Init(int baud, int parity, bool hwflowc, int txOverride, int rxOverride)
{
	if (isInitialized) {
		// Keep the SDK callback flag and peripheral IRQ mask in sync.
		uint32_t mask = __get_PRIMASK();
		__disable_irq();
		serial_irq_set(&sobj, RxIrq, 0);
		__set_PRIMASK(mask);
		if (sobj.uart == RDA_UART1)
			serial_set_flow_control(&sobj, FlowControlNone, NC, NC);
		if (hadFlow && !hwflowc) {
			detach_uart1_pin(UART1_1_RTS, UART1_FUNC_PD);
			detach_uart1_pin(UART1_1_CTS, UART1_FUNC_PD);
		}
		isInitialized = false;
		serial_free(&sobj);
	}

	PinName tx = UART0_TX, rx = UART0_RX;
	if (hwflowc) {
		detach_uart1_pin(UART1_RX, UART1_FUNC_PB);
		detach_uart1_pin(UART1_TX, UART1_FUNC_PB);
		tx = UART1_1_TX;
		rx = UART1_1_RX;
	} else if (CFG_HasFlag(OBK_FLAG_USE_SECONDARY_UART)) {
		detach_uart1_pin(UART1_1_RX, UART1_FUNC_PD);
		detach_uart1_pin(UART1_1_TX, UART1_FUNC_PD);
		tx = UART1_TX;
		rx = UART1_RX;
	}

	extern void rda_console_enable(int enabled);
	rda_console_enable(tx != UART0_TX);
	serial_init(&sobj, tx, rx);
	serial_baud(&sobj, baud);
	serial_format(&sobj, 8, parity, 1);
	if (hwflowc)
		serial_set_flow_control(&sobj, FlowControlRTSCTS, UART1_1_RTS, UART1_1_CTS);
	hadFlow = hwflowc;
	serial_irq_handler(&sobj, uart_cb, (uint32_t)&sobj);
	isInitialized = true;
	serial_irq_set(&sobj, RxIrq, 1);
	return 1;
}

#endif
