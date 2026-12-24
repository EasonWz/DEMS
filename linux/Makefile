# RK3506 应用程序 Makefile

SDK_ROOT      ?= /home/wang/sdk/rk3506_linux6.1_sdk_v1.2.0_evb
TOOLCHAIN     ?= $(SDK_ROOT)/buildroot/output/rockchip_hd_rk3506g_evb_nand/host
CROSS_COMPILE ?= $(TOOLCHAIN)/bin/arm-buildroot-linux-gnueabihf-
CC            := $(CROSS_COMPILE)gcc
TARGET        := dems
BUILD_DIR     := build
SRC_DIR       := src
INC_DIR       := include
COMMON_DIR    := ../common

# 初始序列号（测试回绕时可覆盖: make INITIAL_SEQ=65530）
INITIAL_SEQ   ?= 0

SRCS := $(wildcard $(SRC_DIR)/*.c)
OBJS := $(patsubst $(SRC_DIR)/%.c,$(BUILD_DIR)/%.o,$(SRCS)) \
        $(BUILD_DIR)/frame.o \
        $(BUILD_DIR)/frame_decoder.o \
        $(BUILD_DIR)/ping_tracker.o

CPPFLAGS += -I$(INC_DIR) -I$(COMMON_DIR) \
            -DDEMS_INITIAL_SEQ=$(INITIAL_SEQ) \
            -D_LARGEFILE_SOURCE -D_LARGEFILE64_SOURCE \
            -D_FILE_OFFSET_BITS=64 -D_TIME_BITS=64
CFLAGS   ?= -Wall -Wextra -O2 -D_FORTIFY_SOURCE=1
LDFLAGS  ?=

all: $(BUILD_DIR)/$(TARGET)

$(BUILD_DIR)/$(TARGET): $(OBJS)
	@mkdir -p $(@D)
	$(CC) $(LDFLAGS) -o $@ $^

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

$(BUILD_DIR)/%.o: $(COMMON_DIR)/%.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

clean:
	rm -rf $(BUILD_DIR)

.PHONY: all clean
