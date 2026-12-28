#define _DEFAULT_SOURCE
#define _FILE_OFFSET_BITS 64
#include "split-files.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

enum { HANDLE_LIMIT = 128, DIRECTORY_FLAG = 1u << 30, PATH_BYTES = NS1_FILE_PATH_BYTES };

/* These results cross into the Linux personality, including on newlib hosts. */
enum {
    FS_PERM = 1, FS_NOENT = 2, FS_IO = 5, FS_BADF = 9, FS_NOMEM = 12, FS_ACCESS = 13,
    FS_EXIST = 17, FS_NOTDIR = 20, FS_ISDIR = 21, FS_INVAL = 22, FS_MFILE = 24,
    FS_NOSPC = 28, FS_ROFS = 30, FS_NAMETOOLONG = 36, FS_NOSYS = 38,
    FS_NOTEMPTY = 39, FS_OVERFLOW = 75,
};

typedef struct {
    int fd;
    char *directory;
    bool used, readonly;
} File;

struct IzSplitFiles {
    Ns1SplitFileMailbox mailbox;
    File handles[HANDLE_LIMIT];
    char root[PATH_BYTES];
    int source;
};

typedef struct { uint64_t size; uint32_t mode, pad; int64_t mtime; } WireStat;
typedef struct {
    char relative[PATH_BYTES], physical[PATH_BYTES];
    struct stat info;
    bool alias, exists;
} Path;

static int file_error(void)
{
    switch (errno) {
    case EPERM: return -FS_PERM;
    case ENOENT: return -FS_NOENT;
    case EBADF: return -FS_BADF;
    case ENOMEM: return -FS_NOMEM;
    case EACCES: case ELOOP: return -FS_ACCESS;
    case EEXIST: return -FS_EXIST;
    case ENOTDIR: return -FS_NOTDIR;
    case EISDIR: return -FS_ISDIR;
    case EINVAL: return -FS_INVAL;
    case EMFILE: case ENFILE: return -FS_MFILE;
    case ENOSPC: return -FS_NOSPC;
    case EROFS: return -FS_ROFS;
    case ENAMETOOLONG: return -FS_NAMETOOLONG;
    case ENOSYS: return -FS_NOSYS;
    case ENOTEMPTY: return -FS_NOTEMPTY;
    case EOVERFLOW: return -FS_OVERFLOW;
    default: return -FS_IO;
    }
}

static uint32_t word(const uint8_t *data)
{
    uint32_t value;
    memcpy(&value, data, sizeof value);
    return value;
}

static uint64_t wide(const uint8_t *data)
{
    uint64_t value;
    memcpy(&value, data, sizeof value);
    return value;
}

static int inspect(IzSplitFiles *files, Path *path, bool needed_directory)
{
    path->alias = strcmp(path->relative, IZ_SPLIT_NRO_PATH) == 0;
    int result;
    if (path->alias) {
        result = fstat(files->source, &path->info);
    } else {
        const int size = snprintf(path->physical, sizeof path->physical, "%s%s",
                                  files->root, path->relative[1] ? path->relative : "");
        if (size < 0 || (size_t)size >= sizeof path->physical) return -FS_NAMETOOLONG;
        result = lstat(path->physical, &path->info);
    }
    path->exists = result == 0;
    if (result) {
        if (!needed_directory && errno == ENOENT && !path->alias) return 0;
        return file_error();
    }
    if (S_ISLNK(path->info.st_mode) || !(S_ISREG(path->info.st_mode) || S_ISDIR(path->info.st_mode)))
        return -FS_ACCESS;
    if (needed_directory && !S_ISDIR(path->info.st_mode)) return -FS_NOTDIR;
    return 0;
}

static int resolve(IzSplitFiles *files, Path *path, const uint8_t *input, size_t bytes)
{
    if (bytes < 2 || bytes > PATH_BYTES || input[0] != '/' || input[bytes - 1] ||
        memchr(input, 0, bytes - 1)) return -FS_INVAL;
    strcpy(path->relative, "/");
    size_t used = 1;
    const char *at = (const char *)input + 1;
    while (*at) {
        if (*at == '/') { at++; continue; }
        size_t count = strcspn(at, "/");
        if (memchr(at, ':', count) || memchr(at, '\\', count)) return -FS_INVAL;
        if (count == 1 && at[0] == '.') {
            /* The current prefix was checked before advancing to this part. */
        } else if (count == 2 && !memcmp(at, "..", 2)) {
            while (used > 1 && path->relative[used - 1] != '/') used--;
            if (used > 1) used--;
        } else {
            if (used + count + (used > 1) >= sizeof path->relative) return -FS_NAMETOOLONG;
            if (used > 1) path->relative[used++] = '/';
            memcpy(path->relative + used, at, count);
            used += count;
        }
        path->relative[used] = 0;
        at += count;
        if (*at) {
            int rc = inspect(files, path, true);
            if (rc) return rc;
        }
    }
    return inspect(files, path, false);
}

static bool writable(const Path *path) { return !path->alias && path->relative[1]; }

static int reserve_handle(IzSplitFiles *files)
{
    for (int i = 0; i < HANDLE_LIMIT; i++)
        if (!files->handles[i].used) return i;
    return -FS_MFILE;
}

static int open_file(IzSplitFiles *files, const Path *path, uint32_t flags, uint32_t mode)
{
    const int handle = reserve_handle(files);
    if (handle < 0) return handle;
    File entry = { .fd = -1, .used = true, .readonly = path->alias };
    if ((flags & 3u) == 3u) return -FS_INVAL;
    if (path->exists && S_ISDIR(path->info.st_mode)) {
        if ((flags & 3u) || (flags & (0200u | 01000u | 02000u))) return -FS_ISDIR;
        entry.directory = strdup(path->physical);
        if (!entry.directory) return -FS_NOMEM;
    } else {
        const uint32_t mutations = 3u | 0100u | 0200u | 01000u | 02000u;
        if (!writable(path) && (flags & mutations)) return -FS_ROFS;
        if (flags & 040000u) return path->exists ? -FS_NOTDIR : -FS_NOENT; /* AArch64 O_DIRECTORY */
        int native = (flags & 3u) == 2 ? O_RDWR : (flags & 3u) == 1 ? O_WRONLY : O_RDONLY;
        if (flags & 0100u) native |= O_CREAT;
        if (flags & 0200u) native |= O_EXCL;
        if (flags & 01000u) native |= O_TRUNC;
        if (flags & 02000u) native |= O_APPEND;
#ifdef O_NOFOLLOW
        native |= O_NOFOLLOW;
#endif
        entry.fd = path->alias ? dup(files->source) : open(path->physical, native, mode & 0777u);
        if (entry.fd < 0) return file_error();
    }
    files->handles[handle] = entry;
    return (handle + 1) | (entry.directory ? DIRECTORY_FLAG : 0);
}

static void close_file(File *file)
{
    if (file->fd >= 0) close(file->fd);
    free(file->directory);
    *file = (File){ .fd = -1 };
}

static int reply_stat(Ns1SplitFileMailbox *box, const struct stat *st, bool readonly)
{
    if (box->output_capacity < sizeof(WireStat)) return -FS_OVERFLOW;
    WireStat data = { .size = st->st_size, .mode = st->st_mode, .mtime = st->st_mtime };
    if (readonly) data.mode &= ~0222u;
    memcpy(box->data, &data, sizeof data);
    box->output_bytes = sizeof data;
    return 0;
}

static int list_directory(Ns1SplitFileMailbox *box, const char *path)
{
    DIR *dir = opendir(path);
    if (!dir) return file_error();
    size_t used = 0;
    int result = 0;
    for (;;) {
        errno = 0;
        const struct dirent *entry = readdir(dir);
        if (!entry) { if (errno) result = file_error(); break; }
        const size_t size = strlen(entry->d_name);
        if (size > UINT16_MAX || used + size + 3 > box->output_capacity) {
            result = -FS_OVERFLOW;
            break;
        }
        /* A zero type asks libc to use fstatat, including on filesystems without d_type. */
        box->data[used++] = 0;
        box->data[used++] = (uint8_t)size;
        box->data[used++] = (uint8_t)(size >> 8);
        memcpy(box->data + used, entry->d_name, size);
        used += size;
        result++;
    }
    closedir(dir);
    if (result >= 0) box->output_bytes = used;
    return result;
}

static int by_handle(IzSplitFiles *files, Ns1SplitFileMailbox *box)
{
    const uint32_t op = box->operation;
    const size_t expected = (op == NS1_FILE_READ || op == NS1_FILE_WRITE) ? 16 :
                            op == NS1_FILE_TRUNCATE ? 12 : op == NS1_FILE_FCHMOD ? 8 : 4;
    if (box->argument_bytes != expected) return -FS_INVAL;
    const uint32_t handle = word(box->arguments);
    if (!handle || handle > HANDLE_LIMIT || !files->handles[handle - 1].used) return -FS_BADF;
    File *file = &files->handles[handle - 1];
    struct stat st;
    if (op == NS1_FILE_CLOSE) { close_file(file); return 0; }
    if (op == NS1_FILE_FSTAT) {
        int rc = file->directory ? lstat(file->directory, &st) : fstat(file->fd, &st);
        return rc ? file_error() : reply_stat(box, &st, file->readonly);
    }
    if (op == NS1_FILE_LIST) return file->directory ? list_directory(box, file->directory) : -FS_NOTDIR;
    if (op == NS1_FILE_SYNC && file->readonly) return 0;
    if (op != NS1_FILE_READ && file->readonly) return -FS_ROFS;
    if (op == NS1_FILE_FCHMOD) {
        if (file->directory && !strcmp(file->directory, files->root)) return -FS_ROFS;
        const mode_t mode = word(box->arguments + 4) & 0777u;
        int rc = file->directory ? chmod(file->directory, mode) : fchmod(file->fd, mode);
        return rc && errno != ENOSYS && errno != ENOTSUP ? file_error() : 0;
    }
    if (file->directory) return -FS_ISDIR;
    if (op == NS1_FILE_SYNC) return fsync(file->fd) ? file_error() : 0;
    const uint64_t offset = wide(box->arguments + (op == NS1_FILE_TRUNCATE ? 4 : 8));
    if (offset > INT64_MAX || (uint64_t)(off_t)offset != offset) return -FS_OVERFLOW;
    if (op == NS1_FILE_TRUNCATE) return ftruncate(file->fd, (off_t)offset) ? file_error() : 0;
    const uint32_t amount = word(box->arguments + 4);
    int whence = (op == NS1_FILE_WRITE && amount) ? SEEK_END : SEEK_SET;
    if (op == NS1_FILE_READ && amount > box->output_capacity) return -FS_INVAL;
    if (lseek(file->fd, whence == SEEK_END ? 0 : (off_t)offset, whence) < 0) return file_error();
    const ssize_t size = op == NS1_FILE_READ ? read(file->fd, box->data, amount) :
                                              write(file->fd, box->data, box->input_bytes);
    if (size < 0) return file_error();
    if (op == NS1_FILE_READ) box->output_bytes = size;
    return (int)size;
}

static int by_path(IzSplitFiles *files, Ns1SplitFileMailbox *box)
{
    Path path;
    const uint32_t op = box->operation;
    const uint8_t *input = box->arguments;
    uint32_t bytes = box->argument_bytes;
    if (op == NS1_FILE_OPEN || op == NS1_FILE_CHMOD) {
        if (bytes != (op == NS1_FILE_OPEN ? 8u : 4u)) return -FS_INVAL;
        input = box->data;
        bytes = box->input_bytes;
    }
    int rc = resolve(files, &path, input, bytes);
    if (rc) return rc;
    if (op == NS1_FILE_OPEN) return open_file(files, &path, word(box->arguments), word(box->arguments + 4));
    if (op == NS1_FILE_STAT) return path.exists ? reply_stat(box, &path.info, path.alias) : -FS_NOENT;
    if (op == NS1_FILE_CHDIR) {
        if (!path.exists) return -FS_NOENT;
        if (!S_ISDIR(path.info.st_mode)) return -FS_NOTDIR;
        bytes = strlen(path.relative) + 1;
        if (bytes > box->output_capacity) return -FS_OVERFLOW;
        memcpy(box->data, path.relative, bytes);
        box->output_bytes = bytes;
        return 0;
    }
    if (!writable(&path)) return -FS_ROFS;
    switch (op) {
    case NS1_FILE_MKDIR:
        return mkdir(path.physical, 0700) ? file_error() : 0;
    case NS1_FILE_UNLINK:
        rc = path.exists && S_ISDIR(path.info.st_mode) ? rmdir(path.physical) : unlink(path.physical);
        return rc ? file_error() : 0;
    case NS1_FILE_CHMOD:
        rc = chmod(path.physical, word(box->arguments) & 0777u);
        return rc && errno != ENOSYS && errno != ENOTSUP ? file_error() : 0;
    case NS1_FILE_RENAME: {
        Path target;
        rc = resolve(files, &target, box->data, box->input_bytes);
        if (rc) return rc;
        if (!writable(&target)) return -FS_ROFS;
        return rename(path.physical, target.physical) ? file_error() : 0;
    }
    default: return -FS_NOSYS;
    }
}

IzSplitFiles *iz_split_files_create(const char *work_root, const char *nro)
{
    struct stat st;
    if (!work_root || !nro || !*work_root || strlen(work_root) >= PATH_BYTES ||
        lstat(work_root, &st) || !S_ISDIR(st.st_mode) ||
        lstat(nro, &st) || !S_ISREG(st.st_mode)) return NULL;
    IzSplitFiles *files = calloc(1, sizeof *files);
    if (!files) return NULL;
    files->source = open(nro, O_RDONLY);
    if (files->source < 0) { free(files); return NULL; }
    strcpy(files->root, work_root);
    size_t size = strlen(files->root);
    while (size > 1 && files->root[size - 1] == '/') files->root[--size] = 0;
    files->mailbox.magic = NS1_FILE_MAGIC;
    files->mailbox.version = NS1_FILE_VERSION;
    files->mailbox.bytes = sizeof files->mailbox;
    return files;
}

Ns1SplitFileMailbox *iz_split_files_mailbox(IzSplitFiles *files) { return &files->mailbox; }

bool iz_split_files_matches(IzSplitFiles *files, const void *header, size_t bytes)
{
    if (!bytes || lseek(files->source, 0, SEEK_SET) != 0) return false;
    const uint8_t *expected = header;
    uint8_t buffer[256];
    while (bytes) {
        size_t count = bytes < sizeof buffer ? bytes : sizeof buffer;
        ssize_t size = read(files->source, buffer, count);
        if (size <= 0 || memcmp(buffer, expected, (size_t)size)) return false;
        bytes -= (size_t)size;
        expected += size;
    }
    return true;
}

bool iz_split_files_serve(IzSplitFiles *files)
{
    Ns1SplitFileMailbox *box = &files->mailbox;
    uint32_t requested = NS1_FILE_REQUESTED;
    if (!__atomic_compare_exchange_n(&box->state, &requested, NS1_FILE_WORKING, false,
                                     __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) return false;
    box->output_bytes = 0;
    int32_t result = -FS_INVAL;
    if (box->argument_bytes <= sizeof box->arguments && box->input_bytes <= sizeof box->data &&
        box->output_capacity <= sizeof box->data) {
        switch (box->operation) {
        case NS1_FILE_HELLO: {
            struct timespec now;
            if (box->output_capacity < sizeof(int64_t)) break;
            if (clock_gettime(CLOCK_REALTIME, &now)) { result = file_error(); break; }
            const int64_t ns = (int64_t)now.tv_sec * INT64_C(1000000000) + now.tv_nsec;
            memcpy(box->data, &ns, sizeof ns);
            box->output_bytes = sizeof ns;
            result = 0;
            break;
        }
        case NS1_FILE_CLOSE: case NS1_FILE_READ: case NS1_FILE_WRITE: case NS1_FILE_FSTAT:
        case NS1_FILE_LIST: case NS1_FILE_TRUNCATE: case NS1_FILE_FCHMOD: case NS1_FILE_SYNC:
            result = by_handle(files, box);
            break;
        case NS1_FILE_OPEN: case NS1_FILE_STAT: case NS1_FILE_MKDIR: case NS1_FILE_UNLINK:
        case NS1_FILE_RENAME: case NS1_FILE_CHDIR: case NS1_FILE_CHMOD:
            result = by_path(files, box);
            break;
        default:
            result = -FS_NOSYS;
        }
    }
    box->status = result;
    ns1_file_set_state(box, NS1_FILE_REPLIED);
    return true;
}

void iz_split_files_destroy(IzSplitFiles *files)
{
    if (!files) return;
    for (unsigned i = 0; i < HANDLE_LIMIT; i++)
        if (files->handles[i].used) close_file(&files->handles[i]);
    close(files->source);
    free(files);
}

#include "split-policy.h"

/* Inspect the very same file descriptor served to this pane. Reading only
 * .rodata avoids scanning icons and RomFS, and leaves catalog refresh alone. */
uint32_t iz_split_files_check_nro(IzSplitFiles *files, const void *header, size_t bytes)
{
    return iz_split_files_check_cancelable(files, header, bytes, NULL);
}

uint32_t iz_split_files_check_cancelable(IzSplitFiles *files, const void *header, size_t bytes,
                                         const uint32_t *cancel)
{
    if (!files || !header || bytes < 128 || !iz_split_files_matches(files, header, bytes))
        return IZ_SPLIT_BAD_IMAGE;
    const unsigned char *h = header;
    uint32_t image, start, size;
    memcpy(&image, h + 24, 4);
    memcpy(&start, h + 40, 4);
    memcpy(&size, h + 44, 4);
    struct stat st;
    if (memcmp(h + 16, "NRO0", 4) || fstat(files->source, &st) ||
        st.st_size < 128 || image > (uint64_t)st.st_size || image < 128 ||
        start > image || size > image - start || (size && start < 128))
        return IZ_SPLIT_BAD_IMAGE;
    if (!size) return 0;
    if (lseek(files->source, start, SEEK_SET) != (off_t)start) return IZ_SPLIT_BAD_IMAGE;
    enum { BLOCK = 65536, OVERLAP = 32 };
    unsigned char *buf = malloc(BLOCK + OVERLAP);
    if (!buf) return IZ_SPLIT_BAD_IMAGE;
    uint32_t error = 0;
    size_t tail = 0;
    unsigned retries = 0;
    while (size) {
        if (cancel && __atomic_load_n(cancel, __ATOMIC_ACQUIRE)) {
            error = IZ_SPLIT_BAD_IMAGE;
            break;
        }
        ssize_t got = read(files->source, buf + tail, size > BLOCK ? BLOCK : size);
        if (got < 0 && errno == EINTR && retries++ < 4) continue;
        retries = 0;
        if (got <= 0) { error = IZ_SPLIT_BAD_IMAGE; break; }
        size_t used = tail + got;
        if (split_marker(buf, used)) { error = IZ_SPLIT_LAYERED_FS; break; }
        tail = used < OVERLAP ? used : OVERLAP;
        memmove(buf, buf + used - tail, tail);
        size -= (uint32_t)got;
    }
    free(buf);
    return error;
}
