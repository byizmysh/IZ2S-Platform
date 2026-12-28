#pragma once
#include "../legacy/native/abi.h"

typedef struct {char path[512],arguments[516];u8 header[4096];size_t header_bytes;} IzOunceLaunch;
void iz_ounce_apps_init(const char *self);
void iz_ounce_apps_prefetch(void);
void iz_ounce_apps_invalidate(void);
bool iz_ounce_apps_refresh_pending(void);
void iz_ounce_apps_sd_changed(const char *path,bool may_move_directory);
u32 iz_ounce_apps_scan(IzPlatformApp *apps,u32 capacity,u32 *count);
u32 iz_ounce_apps_prepare(u32 token,IzOunceLaunch *launch);
u32 iz_ounce_apps_remove(u32 token);
bool iz_ounce_apps_icon(u32 token, void *rgba, size_t size);
bool iz_ounce_apps_version(u32 token, char version[16]);
u32 iz_ounce_apps_page(IzPlatformApp *apps,u32 capacity,u32 offset,u32 *count,u32 *total);

bool iz_ounce_apps_details(u32 token,char author[64],char path[512],u64 *bytes);
bool iz_ounce_apps_order_pending(void);
void iz_ounce_apps_order_changed(void);
void iz_ounce_apps_after_first_frame(void);
u32 iz_ounce_apps_shortcut_status(u32 token);
bool iz_ounce_apps_shortcut_details(u32 token,char platform[32],char version[16],char provider[16]);

bool iz_can_media(u32 token);
bool iz_is_media(u32 token);
int iz_media_pick(u32 token,int delta,char label[128]);
int iz_media_confirm(u32 token);
void iz_media_cancel(void);
