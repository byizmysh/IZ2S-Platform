/* SPDX-License-Identifier: ISC
 * Copyright 2026 OunceHEN contributors
 *
 * Both resident images: the tail resident that HEN stages in FS's text tail
 * and the built-in resident it maps into FS's heap.
 *
 * An image is linked as a position-independent executable at zero, so an
 * offset in the image is its link-time address. It begins with its table
 * (resident_header.S), and its relocation records stay inside the loaded
 * image, between __relocations_start and __relocations_end, where HEN finds
 * them through the table and applies them for the address the image runs at
 * (resident_image.hpp). __resident_end is the image's size. */
PHDRS {
    resident PT_LOAD FLAGS(5);
}

SECTIONS {
    . = 0;
    .text : ALIGN(16) {
        *(.text.layeredfs_header)
        *(.text.layeredfs_read_entry)
        *(.text.layeredfs_size_entry)
        *(.text*)
    } :resident
    .rodata : ALIGN(16) { *(.rodata*) } :resident
    .data : ALIGN(8) {
        *(.data.layeredfs_context)
        *(.data*)
    } :resident
    .got : ALIGN(8) { *(.got) *(.got.plt) } :resident
    .rela.dyn : ALIGN(8) {
        __relocations_start = .;
        *(.rela.*)
        __relocations_end = .;
    } :resident
    __resident_end = .;
    /* No dynamic linker reads the image: HEN needs only the relocation
     * records above. */
    /DISCARD/ : {
        *(.dynamic)
        *(.dynsym)
        *(.dynstr)
        *(.hash)
        *(.gnu.hash)
        *(.eh_frame*)
        *(.note*)
        *(.comment*)
        *(.interp)
    }
}
