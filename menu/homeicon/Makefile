# SPDX-License-Identifier: GPL-2.0-or-later
#
# nx2-flow's launcher of one game, for its icon on the HOME menu (docs/wiki/HOME-icons.md): out/homeicon.nro, built into the
# menu, which writes a copy of it for a game (source/homeicon.h).
#
#   make        (ounce-devkit)

ifeq ($(strip $(DEVKITPRO)),)
$(error "Please set DEVKITPRO in your environment. export DEVKITPRO=<path to>/devkitpro")
endif
ifeq ($(CONSOLE),switch1)
# (make CONSOLE=switch1: the Switch 1's, with libnx)
include $(DEVKITPRO)/libnx/switch_rules
OUT     := out/switch1
ARCH    := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
CONSOLE_DEFINES := -D__SWITCH__
else
include $(DEVKITPRO)/libounce/switch2_rules
OUT     := out
ARCH    := $(SWITCH2_CPU) -mtp=soft -fPIE
CONSOLE_DEFINES := -D__SWITCH__ -D__SWITCH2__
endif

TARGET  := homeicon
VERSION := 0.1.0
CFLAGS  := -g -O2 -Wall -Wextra -ffunction-sections $(ARCH) $(CONSOLE_DEFINES) -I$(LIBNX)/include -std=gnu11
LDFLAGS := -specs=$(LIBNX)/switch.specs -g $(ARCH)
TOOLS   := $(DEVKITPRO)/tools/bin

.PHONY: all clean
all: $(OUT)/$(TARGET).nro

$(OUT):
	mkdir -p $@

$(OUT)/main.o: source/main.c | $(OUT)
	$(CC) $(CFLAGS) -c $< -o $@

$(OUT)/$(TARGET).elf: $(OUT)/main.o
	$(CC) $(LDFLAGS) $^ -L$(LIBNX)/lib -lnx -o $@

$(OUT)/$(TARGET).nacp: Makefile | $(OUT)
	$(TOOLS)/nacptool --create "nx2-flow game icon" "Olmectron" "$(VERSION)" $@

$(OUT)/$(TARGET).nro: $(OUT)/$(TARGET).elf $(OUT)/$(TARGET).nacp
	$(TOOLS)/elf2nro $< $@ --nacp=$(OUT)/$(TARGET).nacp

clean:
	rm -rf $(OUT)
