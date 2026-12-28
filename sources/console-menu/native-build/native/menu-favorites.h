#pragma once
/* Ordinary SD preferences; no application or game data is changed. */
#include <stdbool.h>
#include <stdint.h>
// The experimental branches share the same shader ABI. Enable each
// native feature only when its persistence and UI are available together.
#define IZ_COLLECTIONS 1
#define IZ_CARD_EDITOR 1
#define IZ_LABEL_INDEX 1
#define IZ_APP_BACKUP 1
#define IZ_FILE_CARDS 1
#define IZ_LIGHT_VIEW 1

#define IZ_FAVORITE_LIMIT 1024
bool iz_favorite_has(const char *id);
bool iz_favorite_set(const char *id, bool enabled);
bool iz_favorites_ready(void);
void iz_favorites_reset(void);
bool iz_show_shortcuts(void);
const uint32_t *iz_preferences(void);
bool iz_store_preferences(const uint32_t values[8]);

// User library. IDs always refer to catalog entries, never a page slot.
void iz_profile_begin(void);
void iz_profile_ready(void);
bool iz_simple_mode(void);
bool iz_simple_set(bool enabled);
bool iz_light_mode(void);
bool iz_light_set(bool enabled);
void iz_catalog_rebuild(void);
unsigned iz_profile_view(void);
void iz_profile_set_view(unsigned view);
unsigned iz_profile_rank(const char *id);
const char *iz_profile_title(const char *id);
const char *iz_group_title(unsigned group);
unsigned iz_card_style(const char *id);
unsigned iz_card_groups(const char *id);
bool iz_record_recent(const char *id);
bool iz_update_card(const char *id,const char *title,unsigned style,unsigned groups);
bool iz_group_edit(unsigned group,const char *title,bool clear);
bool iz_group_move(const char *id,unsigned group,int delta);

typedef struct {char id[48],query[17];uint8_t tab,view;uint32_t crc;} IzCursor;
bool iz_cursor_save(const char *id,unsigned tab,const char *query);
bool iz_cursor_read(IzCursor *);
unsigned iz_home_rank(const char *id);
