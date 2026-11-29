// SPDX-License-Identifier: GPL-2.0-only
// The temporary tail bootstrap and the FS-owned mapped resident are built
// separately, then embedded in HEN's image for its one-time installation.
.section .rodata.layeredfs_tail_image, "a"
.balign 16
.global layeredfs_tail_image_start
layeredfs_tail_image_start:
    .incbin "../layeredfs/build/builtin-tail.bin"
.global layeredfs_tail_image_end
layeredfs_tail_image_end:

.section .rodata.layeredfs_builtin_image, "a"
.balign 16
.global layeredfs_builtin_image_start
layeredfs_builtin_image_start:
    .incbin "../layeredfs/build/builtin-resident.bin"
.global layeredfs_builtin_image_end
layeredfs_builtin_image_end:
