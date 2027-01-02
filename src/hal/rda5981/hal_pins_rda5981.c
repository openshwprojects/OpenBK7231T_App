#if PLATFORM_RDA5981

#include "../../new_common.h"
#include "../../logging/logging.h"
#include "../../new_cfg.h"
#include "../../new_pins.h"
#include "../hal_pins.h"
#include "hal_pinmap_rda5981.h"

rdaPinMapping_t g_pins[] = {
	{ "IO0 (B0)",		GPIO_PIN0,		NULL, NULL },
	{ "IO1 (B1/RX1)",	GPIO_PIN1,		NULL, NULL },
	{ "IO2 (B2/TX1)",	GPIO_PIN2,		NULL, NULL },
	{ "IO3 (B3)",		GPIO_PIN3,		NULL, NULL },
	{ "IO4 (B4)",		GPIO_PIN4,		NULL, NULL },
	{ "IO5 (B5)",		GPIO_PIN5,		NULL, NULL },
	{ "IO6 (B6)",		GPIO_PIN6,		NULL, NULL },
	{ "IO7 (B7)",		GPIO_PIN7,		NULL, NULL },
	{ "IO8 (B8)",		GPIO_PIN8,		NULL, NULL },
	{ "IO9 (B9)",		GPIO_PIN9,		NULL, NULL },
	{ "IO10 (A8)",		GPIO_PIN10,		NULL, NULL },
	{ "IO11 (A9)",		GPIO_PIN11,		NULL, NULL },
	{ "IO12 (C0)",		GPIO_PIN12,		NULL, NULL },
	{ "IO13 (C1)",		GPIO_PIN13,		NULL, NULL },
	{ "IO14 (C2)",		GPIO_PIN14,		NULL, NULL },
	{ "IO15 (C3)",		GPIO_PIN15,		NULL, NULL },
	{ "IO16 (C4)",		GPIO_PIN16,		NULL, NULL },
	{ "IO17 (C5)",		GPIO_PIN17,		NULL, NULL },
	{ "IO18 (C6)",		GPIO_PIN18,		NULL, NULL },
	{ "IO19 (C7)",		GPIO_PIN19,		NULL, NULL },
	{ "IO20 (C8)",		GPIO_PIN20,		NULL, NULL },
	{ "IO21 (C9)",		GPIO_PIN21,		NULL, NULL },
	{ "IO22 (D0)",		GPIO_PIN22,		NULL, NULL },
	{ "IO23 (D1)",		GPIO_PIN23,		NULL, NULL },
	{ "IO24 (D2/RX1)",	GPIO_PIN24,		NULL, NULL },
	{ "IO25 (D3/TX1)",	GPIO_PIN25,		NULL, NULL },
	{ "IO26 (A0/RX0)",	GPIO_PIN26,		NULL, NULL },
	{ "IO27 (A1/TX0)",	GPIO_PIN27,		NULL, NULL },
	//{ "IO14 (A2)",		GPIO_PIN14A,	NULL, NULL },
	//{ "IO15 (A3)",		GPIO_PIN15A,	NULL, NULL },
	//{ "IO16 (A4)",		GPIO_PIN16A,	NULL, NULL },
	//{ "IO17 (A5)",		GPIO_PIN17A,	NULL, NULL },
	//{ "IO18 (A6)",		GPIO_PIN18A,	NULL, NULL },
	//{ "IO19 (A7)",		GPIO_PIN19A,	NULL, NULL },
	{ "VBAT",			ADC_PIN2,		NULL, NULL },
};

int g_numPins = sizeof(g_pins) / sizeof(g_pins[0]) - 1;

int HAL_PIN_CanThisPinBePWM(int index)
{
	if(index >= g_numPins)
		return 0;
	rdaPinMapping_t* pin = g_pins + index;
	switch(pin->pin)
	{
		case PA_1:
		case PB_0:
		case PB_3:
		case PB_8:
		case PD_0:
		case PD_1:
		case PD_2:
		case PD_3:
			return 1;
		default: return 0;
	}
}

int PIN_GetPWMIndexForPinIndex(int index)
{
	rdaPinMapping_t* pin = g_pins + index;
	if(index >= g_numPins)
		return -1;
	if(pin->pwm != NULL) return pin->pwm->channel;
	else return HAL_PIN_CanThisPinBePWM(index);
}

const char* HAL_PIN_GetPinNameAlias(int index)
{
	if(index >= g_numPins + 1)
		return "error";
	return g_pins[index].name;
}

void RDA_GPIO_Init(rdaPinMapping_t* pin)
{
	if(pin->gpio != NULL)
	{
		return;
	}
	pin->gpio = os_malloc(sizeof(gpio_t));
	if(!pin->gpio) return;
	memset(pin->gpio, 0, sizeof(gpio_t));
	gpio_init(pin->gpio, pin->pin);
}

void HAL_PIN_SetOutputValue(int index, int iVal)
{
	rdaPinMapping_t* pin = g_pins + index;
	if(index >= g_numPins || pin->gpio == NULL)
		return;
	gpio_write(pin->gpio, iVal ? 1 : 0);
}

int HAL_PIN_ReadDigitalInput(int index)
{
	rdaPinMapping_t* pin = g_pins + index;
	if(index >= g_numPins || pin->gpio == NULL)
		return 0;
	return gpio_read(pin->gpio);
}

void HAL_PIN_Setup_Input_Pullup(int index)
{
	if(index >= g_numPins)
		return;
	rdaPinMapping_t* pin = g_pins + index;
	RDA_GPIO_Init(pin);
	if(pin->gpio == NULL)
		return;
	gpio_dir(pin->gpio, PIN_INPUT);
	gpio_mode(pin->gpio, PullUp);
}

void HAL_PIN_Setup_Input_Pulldown(int index)
{
	if(index >= g_numPins)
		return;
	rdaPinMapping_t* pin = g_pins + index;
	RDA_GPIO_Init(pin);
	if(pin->gpio == NULL)
		return;
	gpio_dir(pin->gpio, PIN_INPUT);
	gpio_mode(pin->gpio, PullDown);
}

void HAL_PIN_Setup_Input(int index)
{
	if(index >= g_numPins)
		return;
	rdaPinMapping_t* pin = g_pins + index;
	RDA_GPIO_Init(pin);
	if(pin->gpio == NULL)
		return;
	gpio_dir(pin->gpio, PIN_INPUT);
	gpio_mode(pin->gpio, PullNone);
}

void HAL_PIN_Setup_Output(int index)
{
	if(index >= g_numPins)
		return;
	HAL_DetachInterrupt(index);
	rdaPinMapping_t* pin = g_pins + index;
	RDA_GPIO_Init(pin);
	if(pin->gpio == NULL)
		return;
	gpio_dir(pin->gpio, PIN_OUTPUT);
	gpio_mode(pin->gpio, PullUp);
}

void HAL_PIN_PWM_Stop(int index)
{
	if(index >= g_numPins || !HAL_PIN_CanThisPinBePWM(index))
		return;
	rdaPinMapping_t* pin = g_pins + index;
	if(pin->pwm == NULL) return;
	//pwmout_stop(pin->pwm);
	pwmout_free(pin->pwm);
	os_free(pin->pwm);
	pin->pwm = NULL;
}

static int pwmPeer(int index)
{
	switch(index)
	{
		case 0: return 24;
		case 24: return 0;
		case 8: return 22;
		case 22: return 8;
		case 25: return 27;
		case 27: return 25;
		default: return -1;
	}
}

void HAL_PIN_PWM_Start(int index, int freq)
{
	int peer = pwmPeer(index);
	if(peer >= 0 && g_pins[peer].pwm)
		return; // never overwrite another output when loading legacy roles
	if(index < 0 || freq < 1 || freq > 1000000)
		return; // the driver needs a nonzero whole-microsecond period
	if(index >= g_numPins || !HAL_PIN_CanThisPinBePWM(index))
		return;
	rdaPinMapping_t* pin = g_pins + index;
	if(pin->pwm != NULL)
	{
		pwmout_period_us(pin->pwm, 1000000 / freq);
		return;
	}
	if(pin->gpio != NULL)
	{
		HAL_DetachInterrupt(index);
		//gpio_deinit(pin->gpio);
		os_free(pin->gpio);
		pin->gpio = NULL;
	}
	pin->pwm = os_malloc(sizeof(pwmout_t));
	if(!pin->pwm) return;
	memset(pin->pwm, 0, sizeof(pwmout_t));
	pwmout_init(pin->pwm, pin->pin);
	pwmout_period_us(pin->pwm, 1000000 / freq);
}

void HAL_PIN_PWM_Update(int index, float value)
{
	if(index >= g_numPins || !HAL_PIN_CanThisPinBePWM(index))
		return;
	rdaPinMapping_t* pin = g_pins + index;
	if(pin->pwm == NULL) return;
	pwmout_write(pin->pwm, value / 100);
}

unsigned int HAL_GetGPIOPin(int index)
{
	return index;
}

typedef struct
{
	OBKInterruptHandler handler;
	int index;
} rdaInterrupt_t;

static rdaInterrupt_t interrupts[CHANNEL_NUM];

// Replacing a handler can reuse its slot even if both channels are busy.
static rdaInterrupt_t* irqSlot(int index)
{
	rdaInterrupt_t* available = NULL;
	for(int i = 0; i < CHANNEL_NUM; i++)
	{
		if(!interrupts[i].handler)
			available = &interrupts[i];
		else if(interrupts[i].index == index)
			return &interrupts[i];
	}
	return available;
}

static void RDA_Interrupt(void* arg)
{
	rdaInterrupt_t* slot = arg;
	if(slot->handler)
		slot->handler(slot->index);
}

void HAL_AttachInterrupt(int index, OBKInterruptType mode, OBKInterruptHandler function)
{
	if(!function || index < 0 || index >= g_numPins || gpio_irq_selector(index) < 0 ||
		g_pins[index].pwm || !irqSlot(index))
		return;
	gpio_irq_event event;
	switch(mode)
	{
		case INTERRUPT_RISING:  event = IRQ_RISE; break;
		case INTERRUPT_FALLING: event = IRQ_FALL; break;
		case INTERRUPT_CHANGE:  event = IRQ_BOTH; break;
		default: return;
	}
	if(!g_pins[index].gpio)
		HAL_PIN_Setup_Input(index);
	// Publish the callback and its pad together, before arming the trigger.
	uint32_t mask = __get_PRIMASK();
	__disable_irq();
	gpio_t* gpio = g_pins[index].gpio;
	rdaInterrupt_t* slot = irqSlot(index);
	bool attached = gpio && slot && !gpio_irq_init(gpio, (uint32_t)RDA_Interrupt, (uint32_t)slot);
	if(attached)
	{
		gpio_dir(gpio, PIN_INPUT);
		slot->index = index;
		slot->handler = function;
		gpio_irq_set(gpio, event, 1);
	}
	__set_PRIMASK(mask);
	if(!attached)
		addLogAdv(LOG_WARN, LOG_FEATURE_CFG, "Cannot attach GPIO interrupt on IO%i", index);
}

void HAL_DetachInterrupt(int index)
{
	if(index < 0 || index >= g_numPins)
		return;
	uint32_t mask = __get_PRIMASK();
	__disable_irq();
	rdaInterrupt_t* slot = irqSlot(index);
	if(slot && slot->handler)
	{
		gpio_irq_free(g_pins[index].gpio);
		slot->handler = NULL;
	}
	__set_PRIMASK(mask);
}

#endif // PLATFORM_RDA5981
