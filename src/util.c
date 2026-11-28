#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE
#endif
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include "internal.h"
#define META_IMPLEMENTATION
#include "meta.h"
#include <errno.h>
#include <ftw.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

unsigned int prgm_abi_version(void) { return PRGM_ABI_VERSION; }

const char *prgm_strerror(int err) {
    switch (err) {
        case PRGM_OK:            return "success";
        case PRGM_ERR_EXISTS:    return "already exists";
        case PRGM_ERR_NOT_FOUND: return "not found";
        case PRGM_ERR_INVALID:   return "invalid argument or name";
        case PRGM_ERR_IO:        return "i/o error";
        case PRGM_ERR_ARCHIVE:   return "archive operation error";
        case PRGM_ERR_NOMEM:     return "out of memory";
        case PRGM_ERR_MODULE:    return "module error";
        case PRGM_ERR_ABI:       return "incompatible module ABI";
        case PRGM_ERR_ABORTED:   return "aborted by hook";
        default:                 return "unknown error";
    }
}

int prgm_validate_name(const char *name) {
    if (!name || !*name || !strcmp(name, ".") || !strcmp(name, ".."))
        return PRGM_ERR_INVALID;
    for (const unsigned char *p = (const unsigned char *)name; *p; p++) {
        if (*p == '/' || *p == '\\' || *p <= 32 || *p == 127)
            return PRGM_ERR_INVALID;
    }
    return PRGM_OK;
}

static int ensure_dir(const char *p) {
    struct stat st;
    if (mkdir(p, 0755) == 0)
        return PRGM_OK;
    return (errno == EEXIST && stat(p, &st) == 0 && S_ISDIR(st.st_mode))
        ? PRGM_OK : PRGM_ERR_IO;
}

int prgm_mkdir_p(const char *path) {
    if (!path || !*path) return PRGM_ERR_INVALID;
    char tmp[PATH_MAX];
    size_t len = strlen(path);
    if (len >= sizeof(tmp)) return PRGM_ERR_NOMEM;
    memcpy(tmp, path, len + 1);

    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            if (ensure_dir(tmp) != PRGM_OK) return PRGM_ERR_IO;
            *p = '/';
        }
    }
    return ensure_dir(tmp);
}

static int remove_item(const char *fpath, const struct stat *sb, int tflag, struct FTW *ftwbuf) {
    (void)sb; (void)tflag; (void)ftwbuf;
    return remove(fpath) == 0 ? 0 : -1;
}

int prgm_rmtree(const char *path) {
    return (!path || !*path) ? PRGM_ERR_INVALID :
           (nftw(path, remove_item, 64, FTW_DEPTH | FTW_PHYS) == 0 ? PRGM_OK : PRGM_ERR_IO);
}

int prgm_grow(void **arr, size_t *cap, size_t sz, size_t init) {
    if (!sz || (*cap && *cap > SIZE_MAX / 2 / sz))
        return PRGM_ERR_NOMEM;
    size_t ncap = *cap ? (*cap * 2) : init;
    if (ncap > SIZE_MAX / sz)
        return PRGM_ERR_NOMEM;
    void *nxt = realloc(*arr, ncap * sz);
    if (!nxt)
        return PRGM_ERR_NOMEM;
    *arr = nxt;
    *cap = ncap;
    return PRGM_OK;
}

int prgm_cmp_str(const void *a, const void *b) {
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

void prgm_ctx_set_error(prgm_ctx_t *ctx, const char *fmt, ...) {
    if (!ctx) return;
    if (!fmt) { ctx->last_error[0] = '\0'; return; }
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(ctx->last_error, sizeof(ctx->last_error), fmt, ap);
    va_end(ap);
}

int prgm_xattr_set(const char *path, const char *key, const void *val, size_t len) {
    return xattr_set_raw(path, key, val, len);
}

ptrdiff_t prgm_xattr_get(const char *path, const char *key, void *buf, size_t len) {
    return xattr_get_raw(path, key, buf, len);
}

int prgm_xattr_remove(const char *path, const char *key) {
    return xattr_remove_raw(path, key);
}
