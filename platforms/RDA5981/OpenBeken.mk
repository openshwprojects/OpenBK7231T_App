OBK_SRCS := $(OBK_DIR)/src/
include $(OBK_DIR)/platforms/obk_main.mk
CFLAGS += -DPLATFORM_RDA5981=1 $(OBK_CFLAGS) -I$(OBK_DIR)/include -I$(OBK_DIR)/libraries/berry/src -I$(OBK_DIR)/libraries/easyflash/inc

APP_SRC := $(OBKM_SRC) \
	$(OBK_SRCS)hal/rda5981/hal_ota_rda5981.c \
	$(OBK_SRCS)hal/rda5981/hal_generic_rda5981.c \
	$(OBK_SRCS)hal/rda5981/hal_flashConfig_rda5981.c \
	$(OBK_SRCS)hal/rda5981/hal_flashVars_rda5981.c \
	$(OBK_SRCS)hal/rda5981/hal_main_rda5981.c \
	$(OBK_SRCS)hal/rda5981/hal_pins_rda5981.c \
	$(OBK_SRCS)hal/rda5981/hal_uart_rda5981.c \
	$(OBK_SRCS)hal/rda5981/hal_wifi_rda5981.c \
	$(OBK_DIR)/libraries/easyflash/ports/ef_port.c \
	$(OBK_DIR)/libraries/easyflash/src/easyflash.c \
	$(OBK_DIR)/libraries/easyflash/src/ef_env.c \
	$(OBK_DIR)/libraries/easyflash/src/ef_utils.c \
	$(OBK_DIR)/libraries/mqtt_patched.c

# Opt-in consumer of the UART HAL for local builds and regression tests.
ifeq ($(RDA_UART_TCP),1)
CFLAGS += -DENABLE_DRIVER_UART_TCP=1
endif
