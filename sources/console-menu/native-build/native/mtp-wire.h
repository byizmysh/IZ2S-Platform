#pragma once
#include "mtp.h"
#include <stddef.h>
// Bulk I/O always uses the shared, page-aligned buffer. A short packet
// terminates a container, not each chunk in a streamed object.
#define MTP_BLOCK (256u * 1024)
typedef struct {
  uint8_t *buffer;
  unsigned packet;
  int (*receive)(size_t capacity);
  bool (*send)(size_t bytes, bool end);
  bool (*cancelled)(void);
  void (*progress)(unsigned phase, const char *name, uint64_t bytes,
                   uint64_t total);
  bool (*space)(uint64_t *total, uint64_t *available);
  bool (*publish)(const char *stage, const char *target);
} MtpWire;
bool iz_mtp_session(const MtpWire *io);
