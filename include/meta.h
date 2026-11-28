#ifndef META_H
#define META_H

#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE
#endif
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include <stdbool.h>
#include <stdint.h>

#if defined(_WIN32) || defined(__CYGWIN__)
#  ifdef PRGM_BUILDING
#    define META_API __declspec(dllexport)
#  else
#    define META_API __declspec(dllimport)
#  endif
#elif defined(__GNUC__) && __GNUC__ >= 4
#  define META_API __attribute__((visibility("default")))
#else
#  define META_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

META_API int meta_save(const char *filepath, uint32_t meta);
META_API bool meta_load(const char *filepath, uint32_t *out_meta);
META_API int meta_delete(const char *filepath);

#ifdef __cplusplus
}
#endif

#endif /* META_H */

#ifdef META_IMPLEMENTATION

#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE
#endif
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#if !defined(_WIN32)
  #include <fcntl.h>
  #include <sys/file.h>
  #include <unistd.h>
#endif

#if defined(__linux__)
  #include <sys/xattr.h>
#elif defined(__APPLE__)
  #include <sys/xattr.h>
#elif defined(__FreeBSD__)
  #include <sys/extattr.h>
#endif

#ifndef O_DIRECTORY
#define O_DIRECTORY 0
#endif
#ifndef O_CLOEXEC
#define O_CLOEXEC 0
#endif

#define META_XATTR_KEY   "user.prgm.meta"
#define META_MAX_ENTRIES 256
#define META_PATH_MAX    4096

typedef struct {
    uint8_t magic[3];
    uint8_t version;
} meta_hdr_t;

typedef struct {
    uint32_t name_hash;
    uint32_t meta;
} meta_entry_t;

typedef struct {
    meta_hdr_t   hdr;
    meta_entry_t entries[META_MAX_ENTRIES];
} meta_table_t;

/* --- Platform xattr wrappers --- */

static int xattr_set_raw(const char *path, const char *key, const void *val, size_t len) {
#if defined(__linux__)
    return setxattr(path, key, val, len, 0);
#elif defined(__APPLE__)
    return setxattr(path, key, val, len, 0, 0);
#elif defined(__FreeBSD__)
    return extattr_set_file(path, EXTATTR_NAMESPACE_USER, key, val, len) >= 0 ? 0 : -1;
#elif defined(_WIN32)
    char ads[META_PATH_MAX];
    int n = snprintf(ads, sizeof(ads), "%s:%s", path, key);
    if (n < 0 || (size_t)n >= sizeof(ads)) return -1;
    FILE *f = fopen(ads, "wb");
    if (!f) return -1;
    size_t w = fwrite(val, 1, len, f);
    fclose(f);
    return (w == len) ? 0 : -1;
#else
    (void)path; (void)key; (void)val; (void)len;
    errno = ENOTSUP;
    return -1;
#endif
}

static ptrdiff_t xattr_get_raw(const char *path, const char *key, void *buf, size_t len) {
#if defined(__linux__)
    return (ptrdiff_t)getxattr(path, key, buf, len);
#elif defined(__APPLE__)
    return (ptrdiff_t)getxattr(path, key, buf, len, 0, 0);
#elif defined(__FreeBSD__)
    return (ptrdiff_t)extattr_get_file(path, EXTATTR_NAMESPACE_USER, key, buf, len);
#elif defined(_WIN32)
    char ads[META_PATH_MAX];
    int n = snprintf(ads, sizeof(ads), "%s:%s", path, key);
    if (n < 0 || (size_t)n >= sizeof(ads)) return -1;
    FILE *f = fopen(ads, "rb");
    if (!f) return -1;
    size_t r = fread(buf, 1, len, f);
    fclose(f);
    return (ptrdiff_t)r;
#else
    (void)path; (void)key; (void)buf; (void)len;
    errno = ENOTSUP;
    return -1;
#endif
}

static int xattr_remove_raw(const char *path, const char *key) {
#if defined(__linux__)
    return removexattr(path, key);
#elif defined(__APPLE__)
    return removexattr(path, key, 0);
#elif defined(__FreeBSD__)
    return extattr_delete_file(path, EXTATTR_NAMESPACE_USER, key);
#elif defined(_WIN32)
    char ads[META_PATH_MAX];
    int n = snprintf(ads, sizeof(ads), "%s:%s", path, key);
    if (n < 0 || (size_t)n >= sizeof(ads)) return -1;
    return remove(ads);
#else
    (void)path; (void)key;
    errno = ENOTSUP;
    return -1;
#endif
}

/* --- Helpers --- */

static uint32_t fnv1a_32(const char *s) {
    uint32_t h = 2166136261u;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        h ^= *p;
        h *= 16777619u;
    }
    return h;
}

static bool split_path(const char *filepath, char *dir_out, size_t dir_sz, const char **base_out) {
    if (!filepath || !*filepath) return false;

    const char *sep = strrchr(filepath, '/');
#if defined(_WIN32)
    const char *bsep = strrchr(filepath, '\\');
    if (bsep && (!sep || bsep > sep)) sep = bsep;
#endif

    if (!sep) {
        if (dir_sz < 2) return false;
        dir_out[0] = '.';
        dir_out[1] = '\0';
        *base_out = filepath;
        return true;
    }

    size_t dir_len = (size_t)(sep - filepath);
    if (dir_len == 0) {
        /* Root directory: "/file" */
        if (dir_sz < 2) return false;
        dir_out[0] = *sep;
        dir_out[1] = '\0';
    } else {
        if (dir_len + 1 > dir_sz) return false;
        memcpy(dir_out, filepath, dir_len);
        dir_out[dir_len] = '\0';
    }

    *base_out = sep + 1;
    return (**base_out != '\0');
}

static size_t table_read(const char *dir, meta_table_t *tbl) {
    ptrdiff_t n = xattr_get_raw(dir, META_XATTR_KEY, tbl, sizeof(*tbl));
    if (n < (ptrdiff_t)sizeof(meta_hdr_t)) return 0;

    if (tbl->hdr.magic[0] != 'P' || tbl->hdr.magic[1] != 'R' ||
        tbl->hdr.magic[2] != 'G' || tbl->hdr.version != 1) {
        return 0;
    }

    size_t payload = (size_t)n - sizeof(meta_hdr_t);
    if (payload % sizeof(meta_entry_t) != 0) return 0;

    size_t count = payload / sizeof(meta_entry_t);
    return count <= META_MAX_ENTRIES ? count : META_MAX_ENTRIES;
}

static int table_write(const char *dir, meta_table_t *tbl, size_t count) {
    tbl->hdr.magic[0] = 'P';
    tbl->hdr.magic[1] = 'R';
    tbl->hdr.magic[2] = 'G';
    tbl->hdr.version  = 1;
    size_t bytes = sizeof(meta_hdr_t) + count * sizeof(meta_entry_t);
    return xattr_set_raw(dir, META_XATTR_KEY, tbl, bytes);
}

static int lock_dir(const char *dir) {
#if !defined(_WIN32)
    int fd = open(dir, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd >= 0) {
        (void)flock(fd, LOCK_EX);
    }
    return fd;
#else
    (void)dir;
    return -1;
#endif
}

static void unlock_dir(int fd) {
#if !defined(_WIN32)
    if (fd >= 0) {
        (void)flock(fd, LOCK_UN);
        close(fd);
    }
#else
    (void)fd;
#endif
}

// PUBLIC


int meta_save(const char *filepath, uint32_t meta) {
    char dir[META_PATH_MAX];
    const char *base = NULL;
    if (!split_path(filepath, dir, sizeof(dir), &base)) return -1;

    uint32_t h = fnv1a_32(base);
    int dir_rc = -1;

    int lock_fd = lock_dir(dir);
    {
        meta_table_t tbl;
        size_t count = table_read(dir, &tbl);

        size_t idx = count;
        for (size_t i = 0; i < count; i++) {
            if (tbl.entries[i].name_hash == h) {
                idx = i;
                break;
            }
        }

        if (idx < count) {
            if (idx + 1 < count) {
                memmove(&tbl.entries[idx], &tbl.entries[idx + 1],
                        (count - idx - 1) * sizeof(meta_entry_t));
            }
            tbl.entries[count - 1].name_hash = h;
            tbl.entries[count - 1].meta = meta;
        } else {
            if (count == META_MAX_ENTRIES) {
                memmove(&tbl.entries[0], &tbl.entries[1],
                        (META_MAX_ENTRIES - 1) * sizeof(meta_entry_t));
                count = META_MAX_ENTRIES - 1;
            }
            tbl.entries[count].name_hash = h;
            tbl.entries[count].meta = meta;
            count++;
        }

        dir_rc = table_write(dir, &tbl, count);
    }
    unlock_dir(lock_fd);

    int file_rc = xattr_set_raw(filepath, META_XATTR_KEY, &meta, sizeof(meta));

    return (dir_rc == 0 || file_rc == 0) ? 0 : -1;
}

bool meta_load(const char *filepath, uint32_t *out_meta) {
    if (!out_meta) return false;

    char dir[META_PATH_MAX];
    const char *base = NULL;
    if (!split_path(filepath, dir, sizeof(dir), &base)) return false;

    uint32_t h = fnv1a_32(base);

    meta_table_t tbl;
    size_t count = table_read(dir, &tbl);
    for (size_t i = 0; i < count; i++) {
        if (tbl.entries[i].name_hash == h) {
            *out_meta = tbl.entries[i].meta;
            return true;
        }
    }

    uint32_t file_meta = 0;
    if (xattr_get_raw(filepath, META_XATTR_KEY, &file_meta, sizeof(file_meta))
            == (ptrdiff_t)sizeof(file_meta)) {
        *out_meta = file_meta;
        (void)meta_save(filepath, file_meta);
        return true;
    }

    return false;
}

int meta_delete(const char *filepath) {
    char dir[META_PATH_MAX];
    const char *base = NULL;
    if (!split_path(filepath, dir, sizeof(dir), &base)) return -1;

    uint32_t h = fnv1a_32(base);
    int dir_rc = 0;

    int lock_fd = lock_dir(dir);
    {
        meta_table_t tbl;
        size_t count = table_read(dir, &tbl);
        for (size_t i = 0; i < count; i++) {
            if (tbl.entries[i].name_hash == h) {
                if (i + 1 < count) {
                    memmove(&tbl.entries[i], &tbl.entries[i + 1],
                            (count - i - 1) * sizeof(meta_entry_t));
                }
                count--;
                dir_rc = (count == 0)
                    ? xattr_remove_raw(dir, META_XATTR_KEY)
                    : table_write(dir, &tbl, count);
                break;
            }
        }
    }
    unlock_dir(lock_fd);

    (void)xattr_remove_raw(filepath, META_XATTR_KEY);
    return dir_rc;
}

#endif /* META_IMPLEMENTATION */
