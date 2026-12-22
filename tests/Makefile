# UART 测试程序 Makefile

SDK_ROOT      ?= /home/wang/sdk/rk3506_linux6.1_sdk_v1.2.0_evb
TOOLCHAIN     ?= $(SDK_ROOT)/buildroot/output/rockchip_hd_rk3506g_evb_nand/host
CROSS_COMPILE ?= $(TOOLCHAIN)/bin/arm-buildroot-linux-gnueabihf-
CC            := $(CROSS_COMPILE)gcc
TARGET        := uart_test
BUILD_DIR     := build
LINUX_DIR     := ../linux

CPPFLAGS += -I$(LINUX_DIR)/include
CFLAGS   ?= -Wall -Wextra -O2

all: $(BUILD_DIR)/$(TARGET)

$(BUILD_DIR)/$(TARGET): uart_test.c $(LINUX_DIR)/src/uart.c $(LINUX_DIR)/include/uart.h
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ uart_test.c $(LINUX_DIR)/src/uart.c

clean:
	rm -rf $(BUILD_DIR)

.PHONY: all clean
