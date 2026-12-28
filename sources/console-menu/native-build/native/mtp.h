#pragma once
#include <stdbool.h>
#include <stdint.h>
enum {
  MTP_OFF,
  MTP_STARTING,
  MTP_WAIT,
  MTP_ON,
  MTP_RX,
  MTP_TX,
  MTP_STOPPING,
  MTP_FAILED
};
typedef struct {
  unsigned phase, error;
  const char *stage;
  uint64_t bytes, total, rate;
  char name[96];
} IzUsbStatus;
// All three lifecycle operations belong to the launcher thread.
enum { MTP_SD, MTP_GAMES, MTP_APPS, MTP_DEST_COUNT };
static inline const char *iz_usb_root(unsigned destination) {
  return destination == MTP_GAMES ? "sdmc:/Games" :
         destination == MTP_APPS ? "sdmc:/switch" : "sdmc:/";
}
static inline const char *iz_usb_label(unsigned destination) {
  return destination == MTP_GAMES ? "Games" :
         destination == MTP_APPS ? "Apps" : "SD Card";
}
void iz_usb_request(bool enable);
void iz_usb_poll(IzUsbStatus *out);
void iz_usb_shutdown(void);
