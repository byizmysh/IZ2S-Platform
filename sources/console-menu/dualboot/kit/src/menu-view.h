#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { IZ_MENU_WIDTH=1280, IZ_MENU_HEIGHT=720 };
typedef struct {
    unsigned selected;
    bool launcher, stock, invalid_mode, fatal, settings;
    unsigned current;
    uint32_t error;
} IzMenuView;

/* RGBA8 pixels, byte stride. No heap, services, file access or graphics API. */
bool iz_menu_draw(uint32_t *pixels, size_t stride, const IzMenuView *view);
