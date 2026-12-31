# SPDX-License-Identifier: GPL-2.0-only
# nuplay-home.nro: puts NUPlay's icon on the HOME menu (README.md). NUPlay carries it inside.
ifeq ($(strip $(DEVKITPRO)),)
$(error "Please set DEVKITPRO in your environment")
endif

VERSION := 1.13.0
BUILD := build
PREFIX := $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-
include $(DEVKITPRO)/libounce/switch2_cpu.mk

ARCH := $(SWITCH2_CPU) -mtp=soft -fPIE
CFLAGS := $(ARCH) -std=gnu11 -O2 -Wall -Wextra -Werror -Wno-format-truncation -ffunction-sections -fdata-sections \
    -D__SWITCH__ -D__SWITCH2__ -DADD_TO_HOME=1 -DEDITION_HOSTS=0 -DSEEDSWAP_VERSION=\"$(VERSION)\" \
    -I$(DEVKITPRO)/portlibs/switch2/include -I$(DEVKITPRO)/libounce/include -I$(DEVKITPRO)/portlibs/switch/include
LDFLAGS := $(ARCH) -specs=$(DEVKITPRO)/libounce/switch.specs -Wl,--gc-sections
LIBS := -L$(DEVKITPRO)/portlibs/switch2/lib -L$(DEVKITPRO)/libounce/lib -L$(DEVKITPRO)/portlibs/switch/lib -lzstd -lz -lnx -lm

# SeedSwap 1.13.0: its installer and what that needs
SEEDSWAP := util plat_switch home home_prebuild pkg nsp crypto hosts klfs titleinfo stage nupkg stand vfs_split wb ncz nup nup_stream fixes compat_words aoc dlcpkg dumpcheck compat/a64 compat/nsofile compat/cmpt compat/compat
FORWARDER := nsp_core lz4_min sha256
# (seedswap/compat/nsofile.c has functions of the same names)
FORWARDER_NAMES := $(foreach f,init update final oneshot,-Dsha256_$(f)=fwd_sha256_$(f))
OBJS := $(BUILD)/main.o $(BUILD)/blobs.o $(BUILD)/sigplugin.o $(BUILD)/standinmod.o $(BUILD)/stb_impl.o $(BUILD)/zbic.o \
    $(addprefix $(BUILD)/ss_,$(addsuffix .o,$(subst /,_,$(SEEDSWAP)))) $(addprefix $(BUILD)/fwd_,$(addsuffix .o,$(FORWARDER)))
HEADERS := $(wildcard seedswap/*.h) $(wildcard seedswap/compat/*.h) $(wildcard forwarder/*.h)

all: $(BUILD)/nuplay-home.nro

$(BUILD):
	mkdir -p $@

$(BUILD)/main.o: source/main.c source/show.h $(HEADERS) | $(BUILD)
	$(PREFIX)gcc $(CFLAGS) -Iseedswap -Iforwarder -c $< -o $@

$(BUILD)/ss_compat_%.o: seedswap/compat/%.c $(HEADERS) | $(BUILD)
	$(PREFIX)gcc $(CFLAGS) -c $< -o $@

$(BUILD)/ss_%.o: seedswap/%.c $(HEADERS) | $(BUILD)
	$(PREFIX)gcc $(CFLAGS) -c $< -o $@

$(BUILD)/fwd_%.o: forwarder/%.c $(HEADERS) | $(BUILD)
	$(PREFIX)gcc $(CFLAGS) -Iseedswap/vendor -include seedswap/stb_cfg.h $(FORWARDER_NAMES) -c $< -o $@

$(BUILD)/stb_impl.o: seedswap/stb_impl.c seedswap/stb_cfg.h | $(BUILD)
	$(PREFIX)gcc $(filter-out -Werror,$(CFLAGS)) -w -c $< -o $@

$(BUILD)/zbic.o: seedswap/zbic.c seedswap/vendor/zstd-zbic/zstd.inc | $(BUILD)
	$(PREFIX)gcc $(filter-out -Werror,$(CFLAGS)) -w -c $< -o $@.full
	$(PREFIX)objcopy --keep-global-symbol=zbic_decompress $@.full $@

$(BUILD)/sigplugin.o: seedswap/sigplugin.S plugin/seedswap-sig.nso | $(BUILD)
	$(PREFIX)gcc $(ARCH) -c $< -o $@

$(BUILD)/standinmod.o: seedswap/standinmod.S standin/standin.nso | $(BUILD)
	$(PREFIX)gcc $(ARCH) -c $< -o $@

# The program inside the icon: ounce-hbloader, which opens NUPlay in place of hbmenu
$(BUILD)/loader_main: $(wildcard loader/switch2/*) | $(BUILD)
	$(MAKE) -C loader/switch2 -f Makefile.clean
	cp loader/build/clean/main $@

$(BUILD)/blobs.o: source/blobs.S $(BUILD)/loader_main | $(BUILD)
	$(PREFIX)gcc $(ARCH) -c $< -o $@

$(BUILD)/nuplay-home.elf: $(OBJS)
	$(PREFIX)gcc $(LDFLAGS) $^ $(LIBS) -o $@

$(BUILD)/nuplay-home.nro: $(BUILD)/nuplay-home.elf
	$(DEVKITPRO)/tools/bin/nacptool --create "NUPlay HOME" "NUPlay" "$(VERSION)" $(BUILD)/nuplay-home.nacp
	$(DEVKITPRO)/tools/bin/elf2nro $< $@ --nacp=$(BUILD)/nuplay-home.nacp

clean:
	rm -rf $(BUILD) loader/build

.PHONY: all clean
