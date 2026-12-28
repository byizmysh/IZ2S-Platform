// Host fixture: each pipe record marks one bulk transfer boundary.
#include "mtp-wire.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
static uint8_t buffer[MTP_BLOCK];
static int receive(size_t cap) {
  uint32_t n = 0;
  if (fread(&n, 4, 1, stdin) != 1 || n > cap || fread(buffer, 1, n, stdin) != n)
    return -1;
  return n;
}
static bool transmit(size_t n, bool end) {
  uint32_t size = n | (end ? 0x80000000u : 0);
  return fwrite(&size, 4, 1, stdout) == 1 &&
         fwrite(buffer, 1, n, stdout) == n && !fflush(stdout);
}
static bool cancelled(void) { return false; }
static void report(unsigned phase, const char *name, uint64_t bytes,
                   uint64_t total) {
  (void)phase;
  (void)name;
  if (bytes > total)
    abort();
}
static bool space(uint64_t *total, uint64_t *freebytes) {
  *total = 1ULL << 36;
  *freebytes = 1ULL << 35;
  return true;
}
static bool publish(const char *a, const char *b) {
  return access(b, F_OK) && errno == ENOENT && !rename(a, b);
}
int main(void) {
  MtpWire io = {buffer,    512,    receive, transmit,
                cancelled, report, space,   publish};
  return !iz_mtp_session(&io);
}
