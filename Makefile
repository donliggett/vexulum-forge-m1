# SPDX-License-Identifier: GPL-3.0-or-later
# Host build: compiles the game core, runs its tests, and builds the packinfo tool,
# with the system C compiler.
# M1 build: `make m1 M1_SDK=<m1-sdk folder>` builds forge-m1.m1app with arm-none-eabi-gcc.
# `make m1host M1_SDK=<m1-sdk folder>` builds the app for the PC, on a stand-in for the M1.

CC ?= cc
CFLAGS ?= -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror
CORE := $(wildcard app/core/*.c)
HEADERS := $(wildcard app/core/*.h) data/forge_ids.h data/forge_tables.h tests/check.h
INCLUDES := -Iapp/core -Idata
TESTS := $(basename $(notdir $(wildcard tests/test_*.c)))
BUILD ?= build

M1_SDK ?=
ARM_PREFIX ?= arm-none-eabi-
M1_FLAGS := -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -nostdlib -nostartfiles
M1_CFLAGS := -std=c99 -Os -Wall -Wextra -Werror -mword-relocations -mlong-calls \
	-fno-common -fdata-sections -ffunction-sections
M1_LDFLAGS := -Wl,-Ur -Wl,--gc-sections -Wl,-e,app_main
HOST_SANITIZE ?=
NEED_SDK = @test -n "$(M1_SDK)" || { echo "Set M1_SDK to your m1-sdk folder, for example M1_SDK=../m1-sdk"; exit 1; }

ifeq ($(OS),Windows_NT)
EXE := .exe
endif

.PHONY: test packinfo m1 m1host clean

test: $(addprefix $(BUILD)/,$(addsuffix $(EXE),$(TESTS)))
	@for t in $(TESTS); do $(BUILD)/$$t$(EXE) || exit 1; done

packinfo: $(BUILD)/packinfo$(EXE)

$(BUILD)/%$(EXE): tests/%.c $(CORE) $(HEADERS)
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(INCLUDES) -o $@ $< $(CORE)

$(BUILD)/packinfo$(EXE): tools/packinfo.c $(CORE) $(HEADERS)
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(INCLUDES) -o $@ $< $(CORE)

m1: $(BUILD)/forge-m1.m1app

$(BUILD)/forge-m1.m1app: app/m1/forge_m1.c $(CORE) $(HEADERS)
	$(NEED_SDK)
	@mkdir -p $(BUILD)
	$(ARM_PREFIX)gcc $(M1_FLAGS) $(M1_CFLAGS) -I$(M1_SDK)/include $(INCLUDES) \
		$(M1_LDFLAGS) -T$(M1_SDK)/linker/m1app.ld -o $@ app/m1/forge_m1.c $(CORE)
	$(ARM_PREFIX)size $@

m1host: $(BUILD)/m1host$(EXE)

$(BUILD)/m1host$(EXE): tools/m1host/m1host.c app/m1/forge_m1.c $(CORE) $(HEADERS)
	$(NEED_SDK)
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(HOST_SANITIZE) -I$(M1_SDK)/include $(INCLUDES) -o $@ \
		tools/m1host/m1host.c app/m1/forge_m1.c $(CORE)

clean:
	rm -rf $(BUILD)
