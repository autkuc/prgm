#ifndef PRGM_INTERNAL_H
#define PRGM_INTERNAL_H

#define _XOPEN_SOURCE 700

#include "prgm.h"
#include <limits.h>
#include <stddef.h>
#include <stdint.h>

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

typedef struct {
    prgm_plugin_desc_t desc;
    void *dl_handle;
} prgm_plugin_entry_t;

struct prgm_ctx {
    char root[PATH_MAX];
    prgm_ops_t ops;
    prgm_plugin_entry_t *plugins;
    size_t plugin_count, plugin_cap;
    char last_error[512];
};

int prgm_roots_get(char *buf, size_t max_len, size_t *out_len);
int prgm_roots_put(const char *buf, size_t len);

int prgm_validate_name(const char *name);
int prgm_mkdir_p(const char *path);
int prgm_rmtree(const char *path);
int prgm_grow(void **arr, size_t *cap, size_t sz, size_t init);
int prgm_cmp_str(const void *a, const void *b);
void prgm_ctx_set_error(prgm_ctx_t *ctx, const char *fmt, ...);

int prgm_xattr_set(const char *path, const char *key, const void *val, size_t len);
ptrdiff_t prgm_xattr_get(const char *path, const char *key, void *buf, size_t len);
int prgm_xattr_remove(const char *path, const char *key);

void prgm_ext_cleanup(prgm_ctx_t *ctx);

#endif