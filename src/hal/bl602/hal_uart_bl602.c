#ifdef PLATFORM_BL602

#include "../../new_pins.h"
#include "../../new_cfg.h"
#include "../../cmnds/cmd_public.h"
#include "../../cmnds/cmd_local.h"
#include "../../logging/logging.h"

#include "../hal_uart.h"
#include <vfs.h>
#include <device/vfs_uart.h>
#include <bl_uart.h>
#include <bl602_uart.h>
#include <bl602_glb.h>
#include <bl_gpio.h>
#include <aos/yloop.h>

//int g_fd;
uint8_t g_id = 1;
int fd_console = -1;

//void UART_RunQuickTick() {
//}
//void MY_UART1_IRQHandler(void)
//{
//	int length;
//	byte buffer[16];
//	//length = aos_read(g_fd, buffer, 1);
//	//if (length > 0) {
//	//	UART_AppendByteToReceiveRingBuffer(buffer[0]);
//	//}
//	int res = bl_uart_data_recv(g_id);
//	if (res >= 0) {
//		addLogAdv(LOG_INFO, LOG_FEATURE_ENERGYMETER, "UART received: %i", res);
//		UART_AppendByteToReceiveRingBuffer(res);
//	}
//}

static void console_cb_read(int fd, void* param)
{
	char buffer[64];  /* adapt to usb cdc since usb fifo is 64 bytes */
	int ret;
	int i;

	ret = aos_read(fd, buffer, sizeof(buffer));
	if(ret > 0)
	{
		if(ret < sizeof(buffer))
		{
			fd_console = fd;
			buffer[ret] = 0;
			addLogAdv(LOG_DEBUG, LOG_FEATURE_ENERGYMETER, "BL602 received: %s", buffer);
			for(i = 0; i < ret; i++)
			{
				UART_AppendByteToReceiveRingBuffer(buffer[i]);
			}
		}
		else
		{
			printf("-------------BUG from aos_read for ret\r\n");
		}
	}
}

void HAL_UART_SendByte(byte b)
{
	aos_write(fd_console, &b, 1);
	//bl_uart_data_send(g_id, b);
}

#define BL602_LAST_GPIO 22

static void BL602_MovePinsOfUART(int port, int tx, int rx)
{
	// TX and RX that the SDK's device tree assigns at boot
	static const uint8_t bootPins[2][2] = { { 16, 7 }, { 4, 3 } };
	GLB_GPIO_Cfg_Type cfg;
	int i;

	// GPIOs eight apart share one UART signal
	if(tx < 0 || rx < 0 || tx > BL602_LAST_GPIO || rx > BL602_LAST_GPIO || tx % 8 == rx % 8)
	{
		addLogAdv(LOG_ERROR, LOG_FEATURE_DRV, "UART pins TX %i RX %i not usable", tx, rx);
		return;
	}
	// A boot pin left connected could drive or feed the signal of a new pin.
	for(i = 0; i < 2; i++)
	{
		int pin = bootPins[port][i];
		if(pin == tx || pin == rx)
			continue;
		// CTS is ignored without flow control
		GLB_UART_Fun_Sel(pin % 8, port ? GLB_UART_SIG_FUN_UART1_CTS : GLB_UART_SIG_FUN_UART0_CTS);
		if(PIN_GetPinRoleForPinIndex(pin) == IOR_None)
			bl_gpio_enable_input(pin, 1, 0);
	}
	GLB_UART_Fun_Sel(tx % 8, port ? GLB_UART_SIG_FUN_UART1_TXD : GLB_UART_SIG_FUN_UART0_TXD);
	GLB_UART_Fun_Sel(rx % 8, port ? GLB_UART_SIG_FUN_UART1_RXD : GLB_UART_SIG_FUN_UART0_RXD);

	cfg.drive = 1;
	cfg.smtCtrl = 1;
	cfg.gpioFun = GPIO_FUN_UART;
	cfg.gpioMode = GPIO_MODE_AF;
	cfg.pullType = GPIO_PULL_UP;
	cfg.gpioPin = rx;
	GLB_GPIO_Init(&cfg);
	cfg.gpioPin = tx;
	GLB_GPIO_Init(&cfg);
}

int HAL_UART_Init(int baud, int parity, bool hwflowc, int txOverride, int rxOverride)
{
	static int port;

	if(fd_console < 0)
	{
		port = CFG_HasFlag(OBK_FLAG_USE_SECONDARY_UART) ? 1 : 0;
		//uint8_t tx_pin = 16;
		//uint8_t rx_pin = 7;
		//bl_uart_init(g_id, tx_pin, rx_pin, 0, 0, baud);
		//g_fd = aos_open(name, 0);
		//bl_uart_int_rx_enable(1);
		//bl_irq_register(UART1_IRQn, MY_UART1_IRQHandler);
		//bl_irq_enable(UART1_IRQn);
		//vfs_uart_init_simple_mode(0, 7, 16, baud, "/dev/ttyS0");
		// Info: serial 1: RX_pin=3 TX_pin=4
		// dev-Board: IO3=Pin 7 	IO4=Pin 26

		if(port)
		{
			fd_console = aos_open("/dev/ttyS1", 0);
		}
		else
		{
			fd_console = aos_open("/dev/ttyS0", 0);
		}
		if(fd_console >= 0)
		{
			aos_ioctl(fd_console, IOCTL_UART_IOC_BAUD_MODE, baud);
			aos_poll_read_fd(fd_console, console_cb_read, (void*)0x12345678);
			addLogAdv(LOG_INFO, LOG_FEATURE_ENERGYMETER, "UART init done");
		}
		else
		{
			addLogAdv(LOG_INFO, LOG_FEATURE_ENERGYMETER, "UART init failed");
		}
	}
	// A lone override keeps the boot pins, as it always has.
	if(fd_console >= 0 && txOverride >= 0 && rxOverride >= 0)
	{
		BL602_MovePinsOfUART(port, txOverride, rxOverride);
	}
	return 1;
}

#define CONSOLE_LINE_SIZE 128

static int g_consoleFd = -1;
static char g_consoleLine[CONSOLE_LINE_SIZE];
static volatile int g_consoleLength;
static volatile bool g_consoleOverflow;
// While set, the main loop owns the line and incoming bytes are dropped.
static volatile bool g_consoleLineReady;
static volatile int g_consoleDropped;

static void command_console_cb_read(int fd, void* param)
{
	char buffer[64];
	int ret;
	int i;

	ret = aos_read(fd, buffer, sizeof(buffer));
	for(i = 0; i < ret; i++)
	{
		char c = buffer[i];

		if(g_consoleLineReady)
		{
			// the second half of a CR LF ending is not lost input
			if(c != '\r' && c != '\n')
				g_consoleDropped++;
		}
		else if(c == '\r' || c == '\n')
		{
			if(g_consoleLength > 0 && !g_consoleOverflow)
			{
				g_consoleLine[g_consoleLength] = 0;
				__sync_synchronize();
				g_consoleLineReady = true;
			}
			else
			{
				g_consoleLength = 0;
				g_consoleOverflow = false;
			}
		}
		else if(g_consoleLength < CONSOLE_LINE_SIZE - 1)
		{
			g_consoleLine[g_consoleLength++] = c;
		}
		else
		{
			// the whole line is discarded, since a truncated one would run with a cut-off argument
			g_consoleOverflow = true;
		}
	}
}

void HAL_UART_StartCommandConsole(void)
{
	if(g_consoleFd >= 0)
		return;
	if(!CFG_HasFlag(OBK_FLAG_USE_SECONDARY_UART))
	{
		addLogAdv(LOG_ERROR, LOG_FEATURE_CMD, "UART commands need flag %i, or drivers share the log UART",
			OBK_FLAG_USE_SECONDARY_UART);
		return;
	}
	// no baud change: the log output shares this UART at the device tree's rate
	g_consoleFd = aos_open("/dev/ttyS0", 0);
	if(g_consoleFd < 0)
	{
		addLogAdv(LOG_ERROR, LOG_FEATURE_CMD, "UART commands: opening the log UART failed");
		return;
	}
	aos_poll_read_fd(g_consoleFd, command_console_cb_read, NULL);
	addLogAdv(LOG_INFO, LOG_FEATURE_CMD, "UART commands accepted on the log UART");
}

void HAL_UART_RunCommandConsole(void)
{
	int dropped;

	if(!g_consoleLineReady)
		return;
	CMD_ExecuteCommand(g_consoleLine, 0);
	dropped = g_consoleDropped;
	g_consoleDropped = 0;
	g_consoleLength = 0;
	g_consoleOverflow = false;
	__sync_synchronize();
	g_consoleLineReady = false;
	if(dropped)
		addLogAdv(LOG_WARN, LOG_FEATURE_CMD, "UART commands: dropped %i bytes sent before the last line ran", dropped);
}

#endif