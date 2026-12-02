# SPDX-License-Identifier: GPL-2.0-only
DEVKITPRO ?= /opt/devkitpro
LIBOUNCE ?= $(DEVKITPRO)/libounce
# The Switch 2 CPU flags (SWITCH2_CPU).
include $(LIBOUNCE)/switch2_cpu.mk
PREFIX := $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-
OUT := build
SOURCES := $(wildcard source/*.cpp)
OBJECTS := $(patsubst source/%.cpp,$(OUT)/%.o,$(SOURCES))
# Code that HEN shares with the bootstrap.
OBJECTS += $(OUT)/policy_package.o $(OUT)/sd_writer.o
# The built-in LayeredFS: its installer and the code HEN shares with the
# resident image, from ../layeredfs.
LAYEREDFS := ../layeredfs
OBJECTS += $(OUT)/fs_image.o $(OUT)/fs_plan.o $(OUT)/fs_sd_capture.o \
           $(OUT)/codefs_hooks.o \
           $(OUT)/tail_image.o $(OUT)/resident_package.o \
           $(OUT)/stage_tail.o $(OUT)/install_hooks.o \
           $(OUT)/layeredfs_images.o $(OUT)/sd_tree_scan.o \
           $(OUT)/storage_bindings.o \
           $(OUT)/romfs_compose.o $(OUT)/romfs_list.o $(OUT)/romfs_image.o \
           $(OUT)/overlay_map.o \
           $(OUT)/resident_adapter.o $(OUT)/resident_image.o \
           $(OUT)/romfs_path.o
# The resident images that HEN embeds. Each describes itself with the table
# at its start (resident_image.hpp); the LayeredFS Makefile builds both.
LAYEREDFS_IMAGES := $(LAYEREDFS)/build/builtin-tail.bin \
                    $(LAYEREDFS)/build/builtin-resident.bin
ARCH := $(SWITCH2_CPU) -mtp=soft -fPIE
CXXFLAGS := $(ARCH) -std=gnu++20 -O2 -Wall -Wextra -Werror \
    -Wno-missing-field-initializers -fno-exceptions -fno-rtti \
    -ffunction-sections -fdata-sections -MMD -MP \
    -D__SWITCH__ -D__SWITCH2__ \
    -I$(LIBOUNCE)/include -I$(DEVKITPRO)/libnx/include -I../libkaihen/include \
    -Isource
LDFLAGS := $(ARCH) -specs=$(OUT)/switch.specs -Wl,--gc-sections \
    -Wl,-Map,$(OUT)/hen.map

all: $(OUT)/main

$(OUT):
	mkdir -p $@

$(OUT)/switch.specs: $(LIBOUNCE)/switch.specs | $(OUT)
	sed 's|%:getenv(DEVKITPRO /libnx/switch.ld)|$(abspath $(LIBOUNCE))/switch.ld|' $< > $@

$(OUT)/%.o: source/%.cpp | $(OUT)
	$(PREFIX)g++ $(CXXFLAGS) -c $< -o $@

$(OUT)/%.o: ../common/%.cpp | $(OUT)
	$(PREFIX)g++ $(CXXFLAGS) -c $< -o $@

$(OUT)/%.o: $(LAYEREDFS)/%.cpp | $(OUT)
	$(PREFIX)g++ $(CXXFLAGS) -c $< -o $@

$(OUT)/romfs_path.o: $(LAYEREDFS)/romfs_path.c | $(OUT)
	$(PREFIX)gcc $(ARCH) -std=c11 -O2 -Wall -Wextra -Werror -MMD -MP \
	    -c $< -o $@

# Runs the LayeredFS build once per make. It leaves an output's timestamp
# unchanged when the output is current.
layeredfs-image:
	$(MAKE) -C $(LAYEREDFS) builtin-image \
	    LIBOUNCE_NX=$(abspath $(LIBOUNCE)) A64_PREFIX=$(PREFIX)

# The empty recipe makes make read each output's timestamp again after the
# LayeredFS build, so HEN is rebuilt only when an output changed.
$(LAYEREDFS_IMAGES): layeredfs-image ;

$(OUT)/layeredfs_images.o: source/layeredfs_images.S $(LAYEREDFS_IMAGES) | $(OUT)
	$(PREFIX)gcc $(ARCH) -c $< -o $@

# HEN links libounce without its allocator (-lounce_core) and keeps
# newlib's malloc: mimalloc's fixed costs do not fit a small heap.
$(OUT)/hen.elf: $(OBJECTS) $(OUT)/switch.specs $(LIBOUNCE)/lib/libounce_core.a
	$(PREFIX)g++ $(LDFLAGS) $(OBJECTS) -L$(LIBOUNCE)/lib -lounce_core -o $@

$(OUT)/main: $(OUT)/hen.elf
	$(DEVKITPRO)/tools/bin/elf2nso $< $@

clean:
	rm -rf $(OUT)

-include $(OBJECTS:.o=.d)
.PHONY: all clean layeredfs-image
