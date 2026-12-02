# SPDX-License-Identifier: GPL-2.0-only
CXX ?= c++
CXXFLAGS ?= -std=c++20 -O2 -Wall -Wextra -Werror
A64_PREFIX ?= /opt/devkitpro/devkitA64/bin/aarch64-none-elf-
LIBOUNCE_NX ?= ../../../../api_reimplement/libounce-nx/nx
include $(LIBOUNCE_NX)/switch2_cpu.mk
# The built-in resident's code pages. HEN's heap layout (BuiltinCodeSize in
# ../hen/source/layeredfs_heap_layout.hpp) must reserve the same size.
BUILTIN_CODE_SIZE := 0x8000
A64_RESIDENT_FLAGS := $(SWITCH2_CPU) -mtp=soft -std=gnu++20 -O2 \
    -Wall -Wextra -Werror -MMD -MP -ffreestanding -fno-builtin \
    -fno-exceptions -fno-rtti -fPIE -mbranch-protection=bti \
    -DLAYEREDFS_RESIDENT_CODE_SIZE=$(BUILTIN_CODE_SIZE)
# For code that runs once when a game starts.
A64_RESIDENT_SMALL_FLAGS := $(A64_RESIDENT_FLAGS) -Os

.DEFAULT_GOAL := all

all: build/codefs-view-test build/codefs-scan-test \
     build/codefs-directory-view-test \
     build/codefs-nso-test build/codefs-nso.a64.o \
     build/codefs-ips-test build/codefs-ips.a64.o \
     build/sd-tree-scan-test build/sd-tree-scan.a64.o \
     build/romfs-compose-test build/romfs-image-test \
     build/fs-arena-test build/fs-arena.a64.o \
     build/sd-file-catalog-test build/sd-file-catalog.a64.o \
     build/romfs-mount-bindings-test build/romfs-mount-bindings.a64.o \
     build/romfs-mount-plan-test \
     build/romfs-mount-plan.a64.o \
     build/codefs-identity-test build/codefs-mount-test \
     build/signed-policy.a64.o \
     build/codefs-package-test build/codefs-package.a64.o \
     build/resident-image-test \
     build/codefs-bindings-test build/fs-sd-capture-test \
     build/codefs-view.a64.o build/codefs-scan.a64.o \
     build/codefs-identity.a64.o build/codefs-mount.a64.o \
     build/codefs-bindings.a64.o build/fs-sd-capture.a64.o \
     build/romfs-path-test build/overlay-map-test \
     build/resident-adapter-test build/resident-adapter-versioned-test \
     build/resident-package-test build/tail-image-test \
     build/storage-identity-test \
     build/storage-bindings-test

build:
	mkdir -p $@

build/codefs-view-test: codefs_view.cpp codefs_view.hpp codefs_view_test.cpp | build
	$(CXX) $(CXXFLAGS) codefs_view.cpp codefs_view_test.cpp -o $@

build/codefs-nso-test: codefs_nso.cpp codefs_nso.hpp \
                       codefs_nso_test.cpp | build
	$(CXX) $(CXXFLAGS) codefs_nso.cpp codefs_nso_test.cpp -o $@

build/codefs-nso.a64.o: codefs_nso.cpp codefs_nso.hpp | build
	$(A64_PREFIX)g++ $(A64_RESIDENT_FLAGS) -c $< -o $@

build/codefs-ips-test: codefs_ips.cpp codefs_ips.hpp \
                       codefs_ips_test.cpp codefs_nso.hpp | build
	$(CXX) $(CXXFLAGS) codefs_ips.cpp codefs_ips_test.cpp -o $@

build/codefs-ips.a64.o: codefs_ips.cpp codefs_ips.hpp \
                          codefs_nso.hpp | build
	$(A64_PREFIX)g++ $(A64_RESIDENT_FLAGS) -c $< -o $@

build/codefs-scan-test: codefs_scan.cpp codefs_scan.hpp codefs_scan_test.cpp \
                        codefs_view.hpp | build
	$(CXX) $(CXXFLAGS) codefs_scan.cpp codefs_scan_test.cpp -o $@

build/codefs-directory-view-test: codefs_directory_view.cpp \
                                  codefs_directory_view.hpp \
                                  codefs_directory_view_test.cpp | build
	$(CXX) $(CXXFLAGS) codefs_directory_view.cpp \
	    codefs_directory_view_test.cpp -o $@

build/sd-tree-scan-test: sd_tree_scan.cpp sd_tree_scan.hpp \
                         sd_tree_scan_test.cpp codefs_scan.hpp | build
	$(CXX) $(CXXFLAGS) sd_tree_scan.cpp sd_tree_scan_test.cpp -o $@

build/sd-tree-scan.a64.o: sd_tree_scan.cpp sd_tree_scan.hpp \
                          codefs_scan.hpp | build
	$(A64_PREFIX)g++ $(SWITCH2_CPU) -mtp=soft -std=gnu++20 -O2 \
	    -Wall -Wextra -Werror -MMD -MP -ffreestanding -fno-builtin \
	    -fno-exceptions -fno-rtti -fPIE -c $< -o $@

build/fs-arena-test: fs_arena.cpp fs_arena.hpp fs_arena_test.cpp | build
	$(CXX) $(CXXFLAGS) fs_arena.cpp fs_arena_test.cpp -o $@

build/fs-arena.a64.o: fs_arena.cpp fs_arena.hpp | build
	$(A64_PREFIX)g++ $(SWITCH2_CPU) -mtp=soft -std=gnu++20 -O2 \
	    -Wall -Wextra -Werror -MMD -MP -ffreestanding -fno-builtin \
	    -fno-exceptions -fno-rtti -fPIE -c $< -o $@

build/sd-file-catalog-test: sd_file_catalog.cpp sd_file_catalog.hpp \
                            sd_file_catalog_test.cpp sd_tree_scan.cpp \
                            fs_arena.cpp | build
	$(CXX) $(CXXFLAGS) sd_file_catalog.cpp sd_tree_scan.cpp \
	    fs_arena.cpp sd_file_catalog_test.cpp -o $@

build/sd-file-catalog.a64.o: sd_file_catalog.cpp sd_file_catalog.hpp \
                             sd_tree_scan.hpp fs_arena.hpp | build
	$(A64_PREFIX)g++ $(SWITCH2_CPU) -mtp=soft -std=gnu++20 -O2 \
	    -Wall -Wextra -Werror -MMD -MP -ffreestanding -fno-builtin \
	    -fno-exceptions -fno-rtti -fPIE -c $< -o $@

build/romfs-mount-bindings-test: romfs_mount_bindings.cpp \
                                 romfs_mount_bindings.hpp \
                                 romfs_mount_bindings_test.cpp | build
	$(CXX) $(CXXFLAGS) romfs_mount_bindings.cpp \
	    romfs_mount_bindings_test.cpp -pthread -o $@

build/romfs-mount-bindings.a64.o: romfs_mount_bindings.cpp \
                                  romfs_mount_bindings.hpp | build
	$(A64_PREFIX)g++ $(SWITCH2_CPU) -mtp=soft -std=gnu++20 -O2 \
	    -Wall -Wextra -Werror -MMD -MP -ffreestanding -fno-builtin \
	    -fno-exceptions -fno-rtti -fPIE -c $< -o $@

build/romfs-path.a64.o: romfs_path.c romfs_path.h | build
	$(A64_PREFIX)gcc $(SWITCH2_CPU) -mtp=soft -O2 -Wall -Wextra \
	    -Werror -ffreestanding -fno-builtin -fPIE -c $< -o $@

build/romfs-mount-plan.a64.o: romfs_mount_plan.cpp \
                               romfs_mount_plan.hpp | build
	$(A64_PREFIX)g++ $(SWITCH2_CPU) -mtp=soft -std=gnu++20 -O2 \
	    -Wall -Wextra -Werror -MMD -MP -ffreestanding -fno-builtin \
	    -fno-exceptions -fno-rtti -fPIE -c $< -o $@

build/romfs-path.host.o: romfs_path.c romfs_path.h | build
	$(CC) -std=c11 -O2 -Wall -Wextra -Werror -c $< -o $@

build/romfs-compose-test: romfs_compose.cpp romfs_compose.hpp \
                          romfs_list.cpp romfs_list.hpp \
                          romfs_compose_test.cpp resident_package.cpp \
                          resident_package.hpp build/romfs-path.host.o | build
	$(CXX) $(CXXFLAGS) romfs_compose.cpp romfs_list.cpp romfs_compose_test.cpp \
	    resident_package.cpp build/romfs-path.host.o -o $@

build/romfs-image-test: romfs_image.cpp romfs_image.hpp romfs_image_test.cpp \
                        romfs_compose.cpp romfs_compose.hpp \
                        romfs_list.cpp romfs_list.hpp resident_package.cpp \
                        resident_package.hpp build/romfs-path.host.o | build
	$(CXX) $(CXXFLAGS) romfs_image.cpp romfs_compose.cpp romfs_list.cpp \
	    romfs_image_test.cpp resident_package.cpp \
	    build/romfs-path.host.o -o $@

build/romfs-mount-plan-test: romfs_mount_plan.cpp romfs_mount_plan.hpp \
                             romfs_mount_plan_test.cpp sd_file_catalog.cpp \
                             sd_tree_scan.cpp fs_arena.cpp \
                             romfs_mount_bindings.cpp \
                             storage_bindings.cpp \
                             overlay_map.cpp \
                             build/romfs-path.host.o | build
	$(CXX) $(CXXFLAGS) romfs_mount_plan.cpp romfs_mount_bindings.cpp \
	    sd_file_catalog.cpp \
	    sd_tree_scan.cpp fs_arena.cpp \
	    storage_bindings.cpp \
	    overlay_map.cpp \
	    romfs_mount_plan_test.cpp build/romfs-path.host.o -o $@

build/codefs-identity-test: codefs_identity.cpp codefs_identity.hpp \
                            codefs_identity_test.cpp | build
	$(CXX) $(CXXFLAGS) codefs_identity.cpp codefs_identity_test.cpp -o $@

build/codefs-mount-test: codefs_mount.cpp codefs_mount.hpp \
                         codefs_mount_test.cpp codefs_identity.cpp \
                         codefs_package.cpp codefs_package.hpp \
                         codefs_scan.cpp codefs_view.cpp sd_tree_scan.cpp \
                         signed_policy.cpp signed_policy.hpp | build
	$(CXX) $(CXXFLAGS) codefs_mount.cpp codefs_identity.cpp \
	    codefs_package.cpp codefs_scan.cpp codefs_view.cpp sd_tree_scan.cpp \
	    signed_policy.cpp codefs_mount_test.cpp -o $@

build/codefs-package-test: codefs_package.cpp codefs_package.hpp \
                           codefs_package_test.cpp | build
	$(CXX) $(CXXFLAGS) codefs_package.cpp codefs_package_test.cpp -o $@

build/codefs-bindings-test: codefs_bindings.cpp codefs_bindings.hpp \
                            codefs_bindings_test.cpp | build
	$(CXX) $(CXXFLAGS) codefs_bindings.cpp codefs_bindings_test.cpp -o $@

build/fs-sd-capture-test: fs_sd_capture.cpp fs_sd_capture.hpp \
                          fs_sd_capture_test.cpp | build
	$(CXX) $(CXXFLAGS) fs_sd_capture.cpp fs_sd_capture_test.cpp -o $@

build/fs-sd-capture.a64.o: fs_sd_capture.cpp fs_sd_capture.hpp | build
	$(A64_PREFIX)g++ $(SWITCH2_CPU) -mtp=soft -std=gnu++20 -O2 \
	    -Wall -Wextra -Werror -MMD -MP -ffreestanding -fno-builtin \
	    -fno-exceptions -fno-rtti -fPIE -c $< -o $@

build/codefs-view.a64.o: codefs_view.cpp codefs_view.hpp | build
	$(A64_PREFIX)g++ $(SWITCH2_CPU) -mtp=soft -std=gnu++20 -O2 \
	    -Wall -Wextra -Werror -MMD -MP -ffreestanding -fno-builtin \
	    -fno-exceptions -fno-rtti -fPIE -c $< -o $@

build/codefs-scan.a64.o: codefs_scan.cpp codefs_scan.hpp codefs_view.hpp | build
	$(A64_PREFIX)g++ $(SWITCH2_CPU) -mtp=soft -std=gnu++20 -O2 \
	    -Wall -Wextra -Werror -MMD -MP -ffreestanding -fno-builtin \
	    -fno-exceptions -fno-rtti -fPIE -c $< -o $@

build/codefs-identity.a64.o: codefs_identity.cpp codefs_identity.hpp | build
	$(A64_PREFIX)g++ $(SWITCH2_CPU) -mtp=soft -std=gnu++20 -O2 \
	    -Wall -Wextra -Werror -MMD -MP -ffreestanding -fno-builtin \
	    -fno-exceptions -fno-rtti -fPIE -c $< -o $@

build/signed-policy.a64.o: signed_policy.cpp signed_policy.hpp \
                           codefs_identity.hpp | build
	$(A64_PREFIX)g++ $(A64_RESIDENT_SMALL_FLAGS) -c $< -o $@

build/codefs-mount.a64.o: codefs_mount.cpp codefs_mount.hpp \
                          codefs_identity.hpp codefs_scan.hpp \
                          signed_policy.hpp | build
	$(A64_PREFIX)g++ $(SWITCH2_CPU) -mtp=soft -std=gnu++20 -O2 \
	    -Wall -Wextra -Werror -MMD -MP -ffreestanding -fno-builtin \
	    -fno-exceptions -fno-rtti -fPIE -c $< -o $@

build/codefs-bindings.a64.o: codefs_bindings.cpp codefs_bindings.hpp \
                             codefs_mount.hpp | build
	$(A64_PREFIX)g++ $(SWITCH2_CPU) -mtp=soft -std=gnu++20 -O2 \
	    -Wall -Wextra -Werror -MMD -MP -ffreestanding -fno-builtin \
	    -fno-exceptions -fno-rtti -fPIE -c $< -o $@

build/codefs-runtime.a64.o: codefs_runtime.cpp codefs_bindings.hpp \
                            codefs_mount.hpp codefs_directory_view.hpp | build
	$(A64_PREFIX)g++ $(SWITCH2_CPU) -mtp=soft -std=gnu++20 -O2 \
	    -Wall -Wextra -Werror -MMD -MP -ffreestanding -fno-builtin \
	    -fno-exceptions -fno-rtti -fPIE -mbranch-protection=bti \
	    -c $< -o $@

build/codefs-ips-runtime.a64.o: codefs_ips_runtime.cpp codefs_bindings.hpp \
                                codefs_ips.hpp codefs_nso.hpp fs_arena.hpp | build
	$(A64_PREFIX)g++ $(A64_RESIDENT_FLAGS) -c $< -o $@

build/codefs-package.a64.o: codefs_package.cpp codefs_package.hpp | build
	$(A64_PREFIX)g++ $(A64_RESIDENT_FLAGS) -c $< -o $@

build/codefs-virtual-file.a64.o: codefs_virtual_file.cpp \
                                 codefs_virtual_file.hpp \
                                 codefs_bindings.hpp fs_arena.hpp | build
	$(A64_PREFIX)g++ $(A64_RESIDENT_FLAGS) -c $< -o $@

build/codefs-package-runtime.a64.o: codefs_package_runtime.cpp \
                                    codefs_virtual_file.hpp \
                                    codefs_bindings.hpp | build
	$(A64_PREFIX)g++ $(A64_RESIDENT_FLAGS) -c $< -o $@

build/codefs-directory-view.a64.o: codefs_directory_view.cpp \
                                   codefs_directory_view.hpp | build
	$(A64_PREFIX)g++ $(SWITCH2_CPU) -mtp=soft -std=gnu++20 -O2 \
	    -Wall -Wextra -Werror -MMD -MP -ffreestanding -fno-builtin \
	    -fno-exceptions -fno-rtti -fPIE -mbranch-protection=bti \
	    -c $< -o $@

# Host tests of the resident and of the installer code HEN shares with it.
build/romfs-path-test: romfs_path_test.c romfs_path.c romfs_path.h | build
	$(CC) -std=c11 -O2 -Wall -Wextra -Werror \
	    romfs_path_test.c romfs_path.c -o $@

build/overlay-map-test: overlay_map.cpp overlay_map_test.cpp overlay_map.hpp | build
	$(CXX) $(CXXFLAGS) overlay_map.cpp overlay_map_test.cpp -o $@

build/resident-adapter-test: overlay_map.cpp resident_adapter.cpp \
                             storage_bindings.cpp resident_adapter_test.cpp \
                             storage_bindings.hpp overlay_map.hpp \
                             resident_adapter.hpp resident_entry.hpp \
                             resident_memory_layout.h | build
	$(CXX) $(CXXFLAGS) overlay_map.cpp resident_adapter.cpp \
	    storage_bindings.cpp resident_adapter_test.cpp -o $@

build/resident-adapter-versioned-test: overlay_map.cpp resident_adapter.cpp \
                                       storage_identity.cpp \
                                       resident_adapter_test.cpp \
                                       storage_bindings.cpp \
                                       storage_bindings.hpp overlay_map.hpp \
                                       resident_adapter.hpp resident_entry.hpp \
                                       resident_memory_layout.h \
                                       storage_identity.hpp | build
	$(CXX) $(CXXFLAGS) -pthread -DLAYEREDFS_VERSIONED overlay_map.cpp \
	    resident_adapter.cpp storage_identity.cpp storage_bindings.cpp \
	    resident_adapter_test.cpp -o $@

build/resident-package-test: resident_package.cpp resident_package_test.cpp \
                             resident_package.hpp resident_adapter.hpp \
                             overlay_map.hpp | build
	$(CXX) $(CXXFLAGS) resident_package.cpp resident_package_test.cpp -o $@

# Checks the tail image against the linked temporary resident.
build/tail-image-test: tail_image.cpp tail_image_test.cpp resident_package.cpp \
                       resident_image.cpp tail_image.hpp resident_package.hpp \
                       resident_image.hpp build/builtin-tail.bin \
                       build/builtin-resident.bin
	$(CXX) $(CXXFLAGS) tail_image.cpp resident_package.cpp resident_image.cpp \
	    tail_image_test.cpp -o $@

build/resident-image-test: resident_image.cpp resident_image.hpp \
                           resident_image_test.cpp | build
	$(CXX) $(CXXFLAGS) resident_image.cpp resident_image_test.cpp -o $@

build/storage-identity-test: storage_identity.cpp storage_identity_test.cpp \
                             storage_identity.hpp | build
	$(CXX) $(CXXFLAGS) storage_identity.cpp storage_identity_test.cpp -o $@

build/storage-bindings-test: storage_bindings.cpp storage_bindings_test.cpp \
                             storage_bindings.hpp resident_adapter.hpp | build
	$(CXX) $(CXXFLAGS) storage_bindings.cpp storage_bindings_test.cpp -o $@

test: all
	./build/romfs-compose-test
	./build/romfs-image-test
	./build/codefs-nso-test
	./build/codefs-ips-test
	./build/codefs-view-test
	./build/codefs-scan-test
	./build/codefs-directory-view-test
	./build/sd-tree-scan-test
	./build/fs-arena-test
	./build/sd-file-catalog-test
	./build/romfs-mount-bindings-test
	./build/romfs-mount-plan-test
	./build/codefs-identity-test
	./build/codefs-mount-test
	./build/codefs-package-test
	./build/resident-image-test
	./build/codefs-bindings-test
	./build/fs-sd-capture-test
	./build/romfs-path-test
	./build/overlay-map-test
	./build/resident-adapter-test
	./build/resident-adapter-versioned-test
	./build/resident-package-test
	./build/tail-image-test
	./build/storage-identity-test
	./build/storage-bindings-test

# The built-in resident has BUILTIN_CODE_SIZE code pages and is installed by
# HEN.
build/builtin-resident-entry.o: resident_entry.S \
                                resident_memory_layout.h | build
	$(A64_PREFIX)gcc -DLAYEREDFS_MAPPED_RESIDENT -DLAYEREDFS_BUILTIN \
	    -DLAYEREDFS_RESIDENT_CODE_SIZE=$(BUILTIN_CODE_SIZE) -c $< -o $@

build/codefs-entry.o: codefs_entry.S | build
	$(A64_PREFIX)gcc -c $< -o $@

build/builtin-resident-adapter.o: resident_adapter.cpp \
                                  resident_adapter.hpp \
                                  resident_memory_layout.h | build
	$(A64_PREFIX)g++ $(A64_RESIDENT_FLAGS) -DLAYEREDFS_VERSIONED \
	    -DLAYEREDFS_BUILTIN -c $< -o $@

build/builtin-%.o: %.cpp | build
	$(A64_PREFIX)g++ $(A64_RESIDENT_FLAGS) -c $< -o $@

# The resident's table, listing every entry and slot (resident_image.hpp).
build/builtin-resident-header.o: resident_header.S | build
	$(A64_PREFIX)gcc -DLAYEREDFS_BUILTIN -c $< -o $@

build/builtin-tail-header.o: resident_header.S | build
	$(A64_PREFIX)gcc -c $< -o $@

# Both images are position-independent executables linked at zero with
# resident.ld; HEN applies their relocations for where each one runs.
RESIDENT_LINK_FLAGS := -nostdlib -pie -Wl,--no-dynamic-linker -Wl,-z,text \
    -Wl,-T,resident.ld -Wl,--build-id=none -Wl,-e,layeredfsReadEntry

build/builtin-resident.elf: build/builtin-resident-header.o \
                            build/builtin-resident-entry.o \
                            build/codefs-entry.o \
                            build/builtin-resident-adapter.o \
                            build/builtin-overlay_map.o \
                            build/builtin-storage_identity.o \
                            build/builtin-storage_bindings.o \
                            build/romfs-mount-bindings.a64.o \
                            build/codefs-view.a64.o build/codefs-scan.a64.o \
                            build/codefs-identity.a64.o \
                            build/codefs-mount.a64.o \
                            build/signed-policy.a64.o \
                            build/sd-tree-scan.a64.o \
                            build/fs-arena.a64.o \
                            build/codefs-bindings.a64.o \
                            build/codefs-directory-view.a64.o \
                            build/codefs-runtime.a64.o \
                            build/builtin-romfs_path_source.o \
                            build/codefs-nso.a64.o \
                            build/codefs-ips.a64.o \
                            build/codefs-ips-runtime.a64.o \
                            build/codefs-package.a64.o \
                            build/codefs-virtual-file.a64.o \
                            build/codefs-package-runtime.a64.o \
                            resident.ld
	$(A64_PREFIX)g++ $(RESIDENT_LINK_FLAGS) $(filter %.o,$^) -o $@

build/builtin-resident.bin: build/builtin-resident.elf
	$(A64_PREFIX)objcopy -O binary $< $@
	@test $$(stat -c%s $@) -le $$(($(BUILTIN_CODE_SIZE)))

# The tail resident uses the tiny code model, which addresses everything
# PC-relatively at byte granularity, so the same image runs at any 4-byte
# aligned place in an FS text tail.
build/builtin-tail-adapter.o: resident_adapter.cpp \
                              resident_adapter.hpp \
                              resident_memory_layout.h | build
	$(A64_PREFIX)g++ $(A64_RESIDENT_FLAGS) -mcmodel=tiny \
	    -DLAYEREDFS_BOOTSTRAP_ONLY -c $< -o $@

build/builtin-tail-entry.o: resident_entry.S \
                            resident_memory_layout.h | build
	$(A64_PREFIX)gcc -DLAYEREDFS_RESIDENT_CODE_SIZE=$(BUILTIN_CODE_SIZE) \
	    -c $< -o $@

build/builtin-tail.elf: build/builtin-tail-header.o \
                        build/builtin-tail-adapter.o \
                        build/builtin-tail-entry.o \
                        resident.ld
	$(A64_PREFIX)g++ $(RESIDENT_LINK_FLAGS) $(filter %.o,$^) -o $@

build/builtin-tail.bin: build/builtin-tail.elf
	$(A64_PREFIX)objcopy -O binary $< $@

builtin-image: build/builtin-tail.bin build/builtin-resident.bin

build/codefs-hooks.a64.o: codefs_hooks.cpp codefs_hooks.hpp fs_plan.hpp | build
	$(A64_PREFIX)g++ $(A64_RESIDENT_FLAGS) -D__SWITCH__ -D__SWITCH2__ \
	    -Wno-missing-field-initializers \
	    -I$(LIBOUNCE_NX)/include -I../libkaihen/include -c $< -o $@

# The generated FS plans.
build/fs-plan.a64.o: fs_plan.cpp fs_plan.hpp tail_image.hpp \
                     plans/fs-exfat.h plans/fs-nonexfat.h | build
	$(A64_PREFIX)g++ $(A64_RESIDENT_FLAGS) -D__SWITCH__ -D__SWITCH2__ \
	    -Wno-missing-field-initializers -I$(LIBOUNCE_NX)/include -c $< -o $@

builtin-installer: build/codefs-hooks.a64.o build/fs-plan.a64.o

-include $(wildcard build/*.d)
.PHONY: all test builtin-image builtin-installer
