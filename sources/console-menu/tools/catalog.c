#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <dirent.h>
#ifndef __SWITCH__
#define OPENSSL_API_COMPAT 0x10100000L
#include <openssl/sha.h>
#define IZ_ROLLBACK_TEST 1
typedef SHA256_CTX Sha256Context;
#define sha256CalculateHash(dst, src, n) SHA256((const unsigned char *)(src), n, dst)
#define sha256ContextCreate(ctx) SHA256_Init(ctx)
#define sha256ContextUpdate(ctx, p, n) SHA256_Update(ctx, p, n)
#define sha256ContextGetHash(ctx, digest) SHA256_Final(digest, ctx)
#else
#include <switch.h>
#endif
#include "../native-build/native/menu-rollback.h"
#include "../native-build/native/menu-cheese.h"
bool meta(const char *p, char version[16]) {
  IzRbImage image;
  if (!iz_rb_inspect(p, &image, false))
    return false;
  memcpy(version, image.version, 16);
  version[15] = 0;
  return true;
}
unsigned previous(const char *p, char out[16]) { return iz_rollback_probe(p, out); }
bool rollback(const char *p, int action, const char *v, const char *old) {
  return iz_rollback_apply(p, action, v, old);
}
bool receipt(const char *p, char *out) {
  char slug[48], lines[3][80] = {0};
  if (!app_slug(p, slug) || !cheese_managed(slug))
    return false;
  cheese_summary(p, lines);
  const char *prefix = "Cached catalog version   ";
  if (!strncmp(lines[1], prefix, strlen(prefix)))
    snprintf(out, 24, "%.23s", lines[1] + strlen(prefix));
  return true;
}
