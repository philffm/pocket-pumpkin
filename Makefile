# Cross-compile the Mu Palm OS core for Kindle (armv7 hard-float, static musl).
ZIGENV ?= $(HOME)/zigenv
ZIG    := $(ZIGENV)/bin/python -m ziglang
TARGET := arm-linux-musleabihf
CC     := $(ZIG) cc -target $(TARGET) -mcpu=cortex_a9
AR     := $(ZIG) ar
EMU_PATH := src/Mu/src
BUILD := build
include $(EMU_PATH)/makefile.all
CFLAGS := -O2 -std=gnu99 -w $(EMU_DEFINES) -I$(EMU_PATH) -I$(EMU_PATH)/m68k
OBJS := $(patsubst $(EMU_PATH)/%.c,$(BUILD)/%.o,$(EMU_SOURCES_C))

all: $(BUILD)/libmu.a
$(BUILD)/libmu.a: $(OBJS)
	$(AR) rcs $@ $^
$(BUILD)/%.o: $(EMU_PATH)/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@
clean:
	rm -rf $(BUILD)
