// IZ2S USB file transfer. One connection, one worker and one object namespace.
// No launcher rendering or catalog code runs on the USB thread.
#define _POSIX_C_SOURCE 200809L
#include "mtp-wire.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

enum {
  DEVICE = 0x1001,
  OPEN,
  CLOSE,
  STORES,
  STORAGE,
  COUNT,
  HANDLES,
  INFO,
  GET,
  PUTINFO = 0x100c,
  PUT,
  PARTIAL = 0x101b,
  PROPS = 0x9801,
  DESC,
  VALUE,
  LIST = 0x9805,
  PUTLIST = 0x9808,
  PARTIAL64 = 0x95c1
};
enum {
  OK = 0x2001,
  FAIL,
  NOSESSION,
  BADTX,
  UNSUPPORTED,
  INCOMPLETE = 0x2007,
  BADSTORE,
  BADHANDLE,
  READONLY = 0x200e,
  FULL = 0x200c,
  INVALID = 0x201d,
  BADPARENT = 0x201a,
  BADPARAM = 0x201d,
  ALREADY = 0x201e,
  NOINFO = 0x2015,
  BADPROP = 0xa801,
  DATAERR = 0xa806,
  IOERR = 0
};
enum {
  SID = 0x10001,
  FILE_FMT = 0x3000,
  DIR_FMT = 0x3001,
  MAX_IDS = 32768,
  PATH_CAP = 1024
};
enum {
  P_STORAGE = 0xdc01,
  P_FORMAT,
  P_PROTECT,
  P_SIZE,
  P_KIND = 0xdc05,
  P_FILE = 0xdc07,
  P_MODIFIED = 0xdc09,
  P_PARENT = 0xdc0b,
  P_UID = 0xdc41,
  P_NAME = 0xdc44
};
static const uint16_t properties[] = {P_STORAGE, P_FORMAT, P_PROTECT,
                                      P_SIZE,    P_FILE,   P_PARENT,
                                      P_UID,     P_NAME,   P_MODIFIED};
static const uint16_t ops[] = {DEVICE, OPEN,    CLOSE,    STORES, STORAGE,
                               COUNT,  HANDLES, INFO,     GET,    PUTINFO,
                               PUT,    PARTIAL, PROPS,    DESC,   VALUE,
                               LIST,   PUTLIST, PARTIAL64};
typedef struct {
  uint8_t *v;
  size_t pos, end;
  bool bad;
} Buf;
static void wr(Buf *b, uint64_t x, unsigned len) {
  if (b->bad || b->end - b->pos < len) {
    b->bad = true;
    return;
  }
  for (unsigned i = 0; i < len; i++, x >>= 8)
    b->v[b->pos++] = (uint8_t)x;
}
static uint64_t rd(Buf *b, unsigned len) {
  if (b->bad || b->end - b->pos < len) {
    b->bad = true;
    return 0;
  }
  uint64_t v = 0;
  for (unsigned i = 0; i < len; i++)
    v |= (uint64_t)b->v[b->pos++] << (8 * i);
  return v;
}
static void str(Buf *b, const char *s) {
  if (!s || !*s) {
    wr(b, 0, 1);
    return;
  }
  size_t start = b->pos;
  wr(b, 0, 1);
  const unsigned char *p = (const unsigned char *)s;
  while (*p && !b->bad) {
    unsigned c = *p++, more = 0;
    if (c >= 128) {
      if (c < 194 || c > 244) {
        b->bad = true;
        return;
      }
      more = c < 224 ? 1 : c < 240 ? 2 : 3;
      c &= 127u >> (more + 1);
      for (unsigned j = 0; j < more; j++) {
        if ((*p & 192) != 128) {
          b->bad = true;
          return;
        }
        c = (c << 6) | (*p++ & 63);
      }
      if ((more == 2 && c < 2048) || (more == 3 && c < 65536) || c > 0x10ffff ||
          (c >= 0xd800 && c < 0xe000)) {
        b->bad = true;
        return;
      }
    }
    if (c >= 65536) {
      c -= 65536;
      wr(b, 0xd800 + (c >> 10), 2);
      c = 0xdc00 + (c & 1023);
    }
    wr(b, c, 2);
  }
  wr(b, 0, 2);
  if (!b->bad) {
    size_t len = (b->pos - start - 1) / 2;
    if (len > 255)
      b->bad = true;
    else
      b->v[start] = len;
  }
}
static bool read_name(Buf *b, char *out) {
  unsigned units = rd(b, 1), n = 0;
  if (units < 2)
    return false;
  while (--units) {
    uint32_t c = rd(b, 2);
    if (c >= 0xd800 && c < 0xdc00) {
      if (--units == 0)
        return false;
      uint32_t lo = rd(b, 2);
      if (lo < 0xdc00 || lo > 0xdfff)
        return false;
      c = 65536 + ((c - 0xd800) << 10) + (lo - 0xdc00);
    }
    if (c < 32 || (c >= 0xdc00 && c <= 0xdfff))
      return false;
    unsigned k = c < 128 ? 1 : c < 2048 ? 2 : c < 65536 ? 3 : 4;
    if (n + k > 255)
      return false;
    out[n++] = k == 1 ? c : ((0xffu << (8 - k)) | (c >> (6 * (k - 1))));
    while (--k)
      out[n++] = 128 | ((c >> (6 * (k - 1))) & 63);
  }
  out[n] = 0;
  return rd(b, 2) == 0 && !b->bad;
}
static bool valid_name(const char *s) {
  size_t n = strlen(s);
  if (!n || n > 255 || s[0] == '.' || s[n - 1] == ' ' || s[n - 1] == '.' ||
      strpbrk(s, "/\\:*?\"<>|"))
    return false;
  for (; *s; s++)
    if ((unsigned char)*s < 32)
      return false;
  return true;
}
static void array16(Buf *b, const uint16_t *values, unsigned n) {
  wr(b, n, 4);
  for (unsigned i = 0; i < n; i++)
    wr(b, values[i], 2);
}
#define ARRAY(b, v) array16(b, v, sizeof(v) / sizeof(*(v)))
typedef struct {
  char *path;
  uint32_t parent, storage;
  bool folder, scanned, pending;
  uint64_t bytes;
  time_t modified;
} Object;
typedef struct {
  const MtpWire *usb;
  uint32_t session, count, transaction, param[5], reply[3], pending;
  uint16_t code;
  unsigned replies;
  // One global handle table, three logical views of the same SD card.
  // Handle 0 means the root of the requested storage on the wire.
  Object roots[MTP_DEST_COUNT];
  Object *items;
} Server;
static bool valid_store(uint32_t id) {
  return id >= SID && id < SID + MTP_DEST_COUNT;
}
static Object *lookup(Server *s, unsigned id) {
  return id <= s->count && s->items[id].path && !s->items[id].pending
             ? &s->items[id]
             : NULL;
}
static void reset(Server *s) {
  for (unsigned i = 1; i <= s->count; i++)
    free(s->items[i].path);
  s->session = s->pending = s->count = 0;
  for (unsigned i = 0; i < MTP_DEST_COUNT; i++)
    s->roots[i] = (Object){.path = (char *)iz_usb_root(i), .folder = true,
                           .storage = SID + i};
}
static void abandon(Server *s) {
  if (!s->pending)
    return;
  Object *o = s->items + s->pending;
  free(o->path);
  o->path = NULL;
  if (s->count == s->pending)
    s->count--;
  s->pending = 0;
}
static bool join(char *out, const Object *parent, const char *name) {
  if (!valid_name(name))
    return false;
  int n = snprintf(out, PATH_CAP, "%s%s%s", parent->path,
                   parent->path[6] ? "/" : "", name);
  return n > 0 && n < PATH_CAP;
}
static unsigned add(Server *s, unsigned storage, unsigned parent, const char *path, bool folder,
                    uint64_t size, time_t stamp) {
  if (s->count >= MAX_IDS)
    return 0;
  char *copy = strdup(path);
  if (!copy)
    return 0;
  s->items[++s->count] = (Object){.path = copy,
                                  .parent = parent,
                                  .storage = storage,
                                  .folder = folder,
                                  .bytes = size,
                                  .modified = stamp};
  return s->count;
}
static Object *directory(Server *s, uint32_t storage, uint32_t id) {
  if (!id) return valid_store(storage) ? &s->roots[storage - SID] : NULL;
  Object *o = lookup(s, id);
  return o && (storage == UINT32_MAX || storage == o->storage) ? o : NULL;
}

// If the host has already listed the same directory in the other view,
// publish the new handle there too. Unvisited directories scan on demand.
static void mirror_new(Server *s, Object *o) {
  Object *parent = directory(s, o->storage, o->parent);
  if (!parent) return;
  for (unsigned i = 0; i < MTP_DEST_COUNT; i++) {
    Object *other = &s->roots[i];
    if (other->storage != o->storage && other->scanned &&
        !strcasecmp(other->path, parent->path)) {
      add(s, other->storage, 0, o->path, o->folder, o->bytes, o->modified);
      return;
    }
  }
  for (unsigned i = 1; i <= s->count; i++) {
    Object *other = &s->items[i];
    if (other->storage != o->storage && other->scanned &&
        !strcasecmp(other->path, parent->path)) {
      add(s, other->storage, i, o->path, o->folder, o->bytes, o->modified);
      return;
    }
  }
}

static int scan(Server *s, uint32_t storage, uint32_t id) {
  Object *o = directory(s, storage, id);
  if (!o || !o->folder)
    return BADPARENT;
  if (o->scanned)
    return OK;
  DIR *dir = opendir(o->path);
  if (!dir)
    return FAIL;
  unsigned saved = s->count;
  int rc = OK;
  for (;;) {
    if (s->usb->cancelled()) {
      rc = IOERR;
      break;
    }
    errno = 0;
    struct dirent *entry = readdir(dir);
    if (!entry) {
      if (errno)
        rc = FAIL;
      break;
    }
    char path[PATH_CAP];
    struct stat st;
    if (!join(path, o, entry->d_name) || lstat(path, &st) ||
        (!S_ISREG(st.st_mode) && !S_ISDIR(st.st_mode)))
      continue;
    uint8_t check[512];
    Buf name = {check, 0, sizeof check, false};
    str(&name, entry->d_name);
    if (name.bad)
      continue;
    if (!add(s, o->storage, id, path, S_ISDIR(st.st_mode),
             S_ISDIR(st.st_mode) ? 0 : st.st_size, st.st_mtime)) {
      rc = FAIL;
      break;
    }
  }
  closedir(dir);
  if (rc == OK)
    o->scanned = true;
  else
    while (s->count > saved)
      free(s->items[s->count--].path);
  return rc;
}
static int scan_roots(Server *s, uint32_t storage) {
  for (unsigned i = 0; i < MTP_DEST_COUNT; i++) {
    if (storage != UINT32_MAX && storage != SID + i) continue;
    int rc = scan(s, SID + i, 0);
    if (rc != OK) return rc;
  }
  return OK;
}
static int scan_all(Server *s, uint32_t storage) {
  int rc = scan_roots(s, storage);
  if (rc != OK) return rc;
  for (unsigned i = 1; i <= s->count; i++)
    if (s->items[i].folder && (storage == UINT32_MAX || s->items[i].storage == storage)) {
      rc = scan(s, storage, i);
      if (rc != OK)
        return rc;
    }
  return OK;
}
static void header(Buf *b, uint16_t type, uint16_t op, uint32_t tx,
                   uint64_t len) {
  wr(b, len > UINT32_MAX ? UINT32_MAX : len, 4);
  wr(b, type, 2);
  wr(b, op, 2);
  wr(b, tx, 4);
}
static bool receive_header(Server *s, Buf *b, uint64_t *size) {
  int n = s->usb->receive(MTP_BLOCK);
  if (n < 12)
    return false;
  *b = (Buf){s->usb->buffer, 0, (size_t)n, false};
  *size = rd(b, 4);
  return *size >= 12 && rd(b, 2) == 2 && rd(b, 2) == s->code &&
         rd(b, 4) == s->transaction;
}
// Data may have a separate 12-byte header. Consume the final zero packet
// when a full-size receive used up the last packet of a container.
static bool finish_rx(Server *s, size_t n) {
  return n != MTP_BLOCK || s->usb->receive(s->usb->packet) == 0;
}
static bool dataset(Server *s, Buf *b) {
  uint64_t expected;
  if (!receive_header(s, b, &expected) || expected > MTP_BLOCK ||
      b->end > expected)
    return false;
  if (b->end == 12 && expected > 12) {
    int n = s->usb->receive(MTP_BLOCK);
    if (n < 0 || (uint64_t)n + 12 != expected)
      return false;
    b->pos = 0;
    b->end = n;
  } else if (b->end != expected)
    return false;
  return finish_rx(s, b->end);
}
static const char *basename_of(Object *o) { return strrchr(o->path, '/') + 1; }
static unsigned format(Object *o) { return o->folder ? DIR_FMT : FILE_FMT; }
static void date(Buf *b, time_t stamp) {
  char d[24] = {0};
  struct tm tm;
  if (stamp > 0 && gmtime_r(&stamp, &tm))
    strftime(d, sizeof d, "%Y%m%dT%H%M%SZ", &tm);
  str(b, d);
}
static void info(Buf *b, Object *o) {
  wr(b, o->storage, 4);
  wr(b, format(o), 2);
  wr(b, 0, 2);
  wr(b, o->bytes > UINT32_MAX ? UINT32_MAX : o->bytes, 4);
  wr(b, 0, 2);
  for (int i = 0; i < 6; i++)
    wr(b, 0, 4);
  wr(b, o->parent, 4);
  wr(b, o->folder, 2);
  wr(b, 0, 4);
  wr(b, 0, 4);
  str(b, basename_of(o));
  str(b, NULL);
  date(b, o->modified);
  str(b, NULL);
}
static unsigned prop_type(unsigned p) {
  switch (p) {
  case P_STORAGE:
  case P_PARENT:
    return 6;
  case P_FORMAT:
  case P_PROTECT:
    return 4;
  case P_SIZE:
    return 8;
  case P_UID:
    return 10;
  case P_NAME:
  case P_FILE:
  case P_MODIFIED:
    return 0xffff;
  default:
    return 0;
  }
}
static void prop(Buf *b, Object *o, unsigned p) {
  switch (p) {
  case P_STORAGE:
    wr(b, o->storage, 4);
    break;
  case P_PARENT:
    wr(b, o->parent, 4);
    break;
  case P_PROTECT:
    wr(b, 0, 2);
    break;
  case P_FORMAT:
    wr(b, format(o), 2);
    break;
  case P_SIZE:
    wr(b, o->bytes, 8);
    break;
  case P_UID: {
    uint64_t hash = 14695981039346656037ULL;
    for (const unsigned char *c = (const unsigned char *)o->path; *c; c++)
      hash = (hash ^ *c) * 1099511628211ULL;
    wr(b, hash, 8);
    wr(b, o->storage, 8);
    break;
  }
  case P_MODIFIED:
    date(b, o->modified);
    break;
  default:
    str(b, basename_of(o));
    break;
  }
}
static void describe(Buf *b, unsigned p) {
  unsigned type = prop_type(p);
  wr(b, p, 2);
  wr(b, type, 2);
  wr(b, 0, 1);
  if (type == 0xffff)
    wr(b, 0, 1);
  else if (type == 10) {
    wr(b, 0, 8);
    wr(b, 0, 8);
  } else
    wr(b, 0, 1u << (type / 2 - 1));
  wr(b, 0, 4);
  wr(b, 0, 1);
}
static int download(Server *s, Object *o) {
  const MtpWire *w = s->usb;
  if (o->folder)
    return BADHANDLE;
  uint64_t offset = s->param[1], size = o->bytes;
  if (s->code == GET)
    offset = 0;
  if (s->code == PARTIAL64)
    offset |= (uint64_t)s->param[2] << 32;
  if (offset > size)
    return BADPARAM;
  size -= offset;
  if (s->code != GET) {
    uint64_t wanted = s->param[s->code == PARTIAL ? 2 : 3];
    if (size > wanted)
      size = wanted;
    s->reply[s->replies++] = size;
  }
  FILE *file = fopen(o->path, "rb");
  if (!file)
    return BADHANDLE;
  if (fseeko(file, (off_t)offset, SEEK_SET)) {
    fclose(file);
    return FAIL;
  }
  Buf b = {w->buffer, 0, MTP_BLOCK, false};
  header(&b, 2, s->code, s->transaction, size + 12);
  uint64_t done = 0;
  int rc = OK;
  do {
    size_t n = MTP_BLOCK - b.pos;
    if (n > size - done)
      n = size - done;
    if (w->cancelled() || fread(b.v + b.pos, 1, n, file) != n ||
        !w->send(b.pos + n, done + n == size)) {
      rc = IOERR;
      break;
    }
    done += n;
    b.pos = 0;
    w->progress(MTP_TX, basename_of(o), done, size);
  } while (done < size);
  fclose(file);
  return rc;
}
static bool list_name(Buf *b, char name[256]) {
  char fallback[256] = {0};
  unsigned count = rd(b, 4);
  if (count > 1024)
    return false;
  for (unsigned i = 0; i < count; i++) {
    if (rd(b, 4) != 0)
      return false;
    unsigned key = rd(b, 2), type = rd(b, 2);
    if (type == 0xffff) {
      char tmp[256];
      if (key == P_FILE || key == P_NAME) {
        if (!read_name(b, tmp))
          return false;
        strcpy(key == P_FILE ? name : fallback, tmp);
      } else {
        unsigned n = rd(b, 1);
        while (n--)
          rd(b, 2);
      }
    } else if (type > 0 && type <= 10) {
      unsigned n = 1u << ((type - 1) / 2);
      while (n--)
        rd(b, 1);
    } else
      return false;
    if (b->bad)
      return false;
  }
  if (!name[0])
    strcpy(name, fallback);
  return name[0] != 0;
}
static int reservation(Server *s) {
  Buf b;
  char name[256] = {0}, path[PATH_CAP];
  uint64_t bytes;
  unsigned fmt;
  if (!dataset(s, &b))
    return IOERR;
  unsigned parent = s->param[1] == UINT32_MAX ? 0 : s->param[1];
  Object *dir_object = parent ? lookup(s, parent) : NULL;
  uint32_t storage = s->param[0];
  if (!storage) storage = dir_object ? dir_object->storage : SID;
  if (!valid_store(storage)) return BADSTORE;
  if (s->code == PUTINFO) {
    if (b.end - b.pos < 53)
      return INVALID;
    rd(&b, 4);
    fmt = rd(&b, 2);
    rd(&b, 2);
    bytes = rd(&b, 4);
    b.pos += 40;
    if (!read_name(&b, name))
      return INVALID;
  } else {
    fmt = s->param[2];
    bytes = ((uint64_t)s->param[3] << 32) | s->param[4];
    if (!list_name(&b, name))
      return INVALID;
  }
  if (bytes > INT64_MAX)
    return FULL;
  int rc = scan(s, storage, parent);
  if (rc != OK)
    return rc;
  if (!join(path, directory(s, storage, parent), name))
    return INVALID;
  struct stat st;
  if (!lstat(path, &st) || errno != ENOENT)
    return READONLY;
  for (unsigned i = 1; i <= s->count; i++)
    if (s->items[i].parent == parent && !strcasecmp(s->items[i].path, path))
      return READONLY;
  bool dir = fmt == DIR_FMT;
  uint64_t total, freebytes;
  if (!dir && s->usb->space(&total, &freebytes) && bytes > freebytes)
    return FULL;
  unsigned id = add(s, storage, parent, path, dir, dir ? 0 : bytes, time(NULL));
  if (!id)
    return FULL;
  s->pending = id;
  s->items[id].pending = true;
  if (dir) {
    if (mkdir(path, 0777)) {
      abandon(s);
      return FAIL;
    }
    s->items[id].pending = false;
    mirror_new(s, s->items + id);
    s->pending = 0;
  }
  s->reply[0] = storage;
  s->reply[1] = parent;
  s->reply[2] = id;
  s->replies = 3;
  return OK;
}
static int upload(Server *s) {
  if (!s->pending)
    return NOINFO;
  Object *o = &s->items[s->pending];
  const MtpWire *w = s->usb;
  Buf b;
  uint64_t size;
  if (!receive_header(s, &b, &size))
    return IOERR;
  if (size != UINT32_MAX && size != o->bytes + 12)
    return IOERR;
  char stage[PATH_CAP];
  int fd = -1;
  for (int i = 0; i < 32; i++) {
    const char *root = iz_usb_root(o->storage - SID);
    int n = snprintf(stage, sizeof stage, "%s%s.iz2s-mtp-%08x-%d.part",
                     root, root[6] ? "/" : "", s->transaction, i);
    if (n <= 0 || n >= PATH_CAP)
      break;
    fd = open(stage, O_CREAT | O_WRONLY | O_EXCL, 0600);
    if (fd >= 0 || errno != EEXIST)
      break;
  }
  int rc = fd >= 0 ? OK : FAIL;
  uint64_t done = 0;
  for (;;) {
    size_t count = b.end - b.pos;
    if (count > o->bytes - done || w->cancelled()) {
      rc = IOERR;
      break;
    }
    if (rc == OK && count && write(fd, b.v + b.pos, count) != (ssize_t)count)
      rc = errno == ENOSPC ? FULL : FAIL;
    done += count;
    w->progress(MTP_RX, basename_of(o), done, o->bytes);
    if (done == o->bytes) {
      if (!finish_rx(s, b.end))
        rc = IOERR;
      break;
    }
    if (b.end != MTP_BLOCK && !(b.end == 12 && !done && b.pos == 12)) {
      rc = INCOMPLETE;
      break;
    }
    int n = w->receive(MTP_BLOCK);
    if (n <= 0) {
      rc = IOERR;
      break;
    }
    b.pos = 0;
    b.end = n;
  }
  if (fd >= 0) {
    if (rc == OK && fsync(fd))
      rc = FAIL;
    if (close(fd) && rc == OK)
      rc = FAIL;
    if (rc == OK && (w->cancelled() || !w->publish(stage, o->path)))
      rc = FAIL;
    if (rc != OK)
      unlink(stage);
  }
  if (rc == OK) {
    o->pending = false;
    mirror_new(s, o);
    s->pending = 0;
  } else
    abandon(s);
  return rc;
}
static int handle(Server *s) {
  const MtpWire *w = s->usb;
  uint32_t *p = s->param;
  Buf b = {w->buffer, 12, MTP_BLOCK, false};
  Object *o = p[0] ? lookup(s, p[0]) : NULL;
  if (s->code != PUT)
    abandon(s);
  if (!s->session && s->code != DEVICE && s->code != OPEN)
    return NOSESSION;
  switch (s->code) {
  case DEVICE: {
    wr(&b, 100, 2);
    wr(&b, 6, 4);
    wr(&b, 100, 2);
    str(&b, "microsoft.com: 1.0;");
    wr(&b, 0, 2);
    ARRAY(&b, ops);
    wr(&b, 0, 4);
    wr(&b, 0, 4);
    wr(&b, 0, 4);
    const uint16_t formats[] = {FILE_FMT, DIR_FMT};
    ARRAY(&b, formats);
    str(&b, "IZMYSH");
    str(&b, "IZ2S");
    str(&b, "0.7.0");
    str(&b, "495A325300000070");
    break;
  }
  case OPEN:
    if (!p[0])
      return BADPARAM;
    if (s->session) {
      s->reply[s->replies++] = s->session;
      return ALREADY;
    }
    s->session = p[0];
    return OK;
  case CLOSE:
    reset(s);
    return OK;
  case STORES:
    wr(&b, MTP_DEST_COUNT, 4);
    for (unsigned i = 0; i < MTP_DEST_COUNT; i++) wr(&b, SID + i, 4);
    break;
  case STORAGE: {
    if (!valid_store(p[0]))
      return BADSTORE;
    uint64_t total, freebytes;
    if (!w->space(&total, &freebytes))
      return FAIL;
    wr(&b, 4, 2);
    wr(&b, 2, 2);
    wr(&b, 0, 2);
    wr(&b, total, 8);
    wr(&b, freebytes, 8);
    wr(&b, UINT32_MAX, 4);
    str(&b, iz_usb_label(p[0] - SID));
    str(&b, iz_usb_label(p[0] - SID));
    break;
  }
  case COUNT:
  case HANDLES: {
    if (!valid_store(p[0]) && p[0] != UINT32_MAX)
      return BADSTORE;
    uint32_t parent = p[2] == UINT32_MAX ? 0 : p[2];
    int rc = !p[2] ? scan_all(s, p[0]) :
             !parent ? scan_roots(s, p[0]) : scan(s, p[0], parent);
    if (rc != OK)
      return rc;
    uint32_t n = 0;
    b.pos += 4;
    for (unsigned i = 1; i <= s->count; i++) {
      Object *child = lookup(s, i);
      if (!child || (p[0] != UINT32_MAX && child->storage != p[0]) ||
          (p[2] && child->parent != parent) ||
          (p[1] && format(child) != p[1]))
        continue;
      wr(&b, i, 4);
      n++;
    }
    if (s->code == COUNT) {
      s->reply[s->replies++] = n;
      return OK;
    }
    Buf start = {b.v, 12, 16, false};
    wr(&start, n, 4);
    break;
  }
  case INFO:
    if (!o)
      return BADHANDLE;
    info(&b, o);
    break;
  case GET:
  case PARTIAL:
  case PARTIAL64:
    if (!o)
      return BADHANDLE;
    return download(s, o);
  case PUTINFO:
  case PUTLIST:
    return reservation(s);
  case PUT:
    return upload(s);
  case PROPS:
    ARRAY(&b, properties);
    break;
  case DESC:
    if (!prop_type(p[0]))
      return BADPROP;
    describe(&b, p[0]);
    break;
  case VALUE:
    if (!o)
      return BADHANDLE;
    if (!prop_type(p[1]))
      return BADPROP;
    prop(&b, o, p[1]);
    break;
  case LIST: {
    if (p[3])
      return 0xa807;
    if (p[4] > 1)
      return 0xa808;
    if (p[2] != UINT32_MAX && !prop_type(p[2]))
      return BADPROP;
    if (p[0] && p[0] != UINT32_MAX && !o)
      return BADHANDLE;
    if (p[0] == UINT32_MAX) {
      int rc = scan_all(s, UINT32_MAX);
      if (rc != OK)
        return rc;
    } else if (!p[0] || (p[4] && o->folder)) {
      int rc = p[0] ? scan(s, UINT32_MAX, p[0]) : scan_roots(s, UINT32_MAX);
      if (rc != OK)
        return rc;
    }
    // A single GetObjectPropList can describe the entire SD. Measure it
    // once, then stream records without allocating a second catalog.
    uint32_t count = 0, total = 16;
    for (unsigned pass = 0; pass < 2; pass++) {
      if (pass) {
        b.pos = 0;
        header(&b, 2, s->code, s->transaction, total);
        wr(&b, count, 4);
      }
      for (unsigned i = 1; i <= s->count; i++) {
        if (w->cancelled())
          return IOERR;
        Object *item = lookup(s, i);
        if (!item || (p[1] && format(item) != p[1]))
          continue;
        if (p[0] != UINT32_MAX && p[0] != i &&
            (!(p[4] || !p[0]) || item->parent != p[0]))
          continue;
        for (unsigned j = 0; j < sizeof properties / sizeof *properties; j++) {
          unsigned key = properties[j];
          if (p[2] != UINT32_MAX && key != p[2])
            continue;
          uint8_t record[528];
          Buf part = {record, 0, sizeof record, false};
          wr(&part, i, 4);
          wr(&part, key, 2);
          wr(&part, prop_type(key), 2);
          prop(&part, item, key);
          if (part.bad)
            return FAIL;
          if (!pass) {
            total += part.pos;
            count++;
            continue;
          }
          size_t cursor = 0;
          while (cursor < part.pos) {
            if (b.pos == MTP_BLOCK) {
              if (!w->send(b.pos, false))
                return IOERR;
              b.pos = 0;
            }
            size_t len = part.pos - cursor;
            if (len > MTP_BLOCK - b.pos)
              len = MTP_BLOCK - b.pos;
            memcpy(b.v + b.pos, record + cursor, len);
            b.pos += len;
            cursor += len;
          }
        }
      }
    }
    return w->send(b.pos, true) ? OK : IOERR;
  }
  default:
    return UNSUPPORTED;
  }
  if (b.bad)
    return FAIL;
  Buf h = {b.v, 0, 12, false};
  header(&h, 2, s->code, s->transaction, b.pos);
  return w->send(b.pos, true) ? OK : IOERR;
}
bool iz_mtp_session(const MtpWire *io) {
  Server s = {.usb = io, .items = calloc(MAX_IDS + 1, sizeof(Object))};
  if (!s.items)
    return false;
  reset(&s);
  while (!io->cancelled()) {
    int n = io->receive(io->packet);
    if (n < 12 || n > 32 || n % 4)
      break;
    Buf b = {io->buffer, 0, (size_t)n, false};
    if (rd(&b, 4) != (unsigned)n || rd(&b, 2) != 1)
      break;
    s.code = rd(&b, 2);
    s.transaction = rd(&b, 4);
    for (unsigned i = 0; i < 5; i++)
      s.param[i] = b.pos < b.end ? rd(&b, 4) : 0;
    s.replies = 0;
    int rc = handle(&s);
    if (!rc)
      break;
    Buf reply = {b.v, 0, 32, false};
    header(&reply, 3, rc, s.transaction, 12 + 4 * s.replies);
    for (unsigned i = 0; i < s.replies; i++)
      wr(&reply, s.reply[i], 4);
    if (!io->send(reply.pos, true))
      break;
    if (s.code == GET || s.code == PUT || s.code == PARTIAL ||
        s.code == PARTIAL64)
      io->progress(MTP_ON, NULL, 0, 0);
  }
  reset(&s);
  free(s.items);
  return true;
}
