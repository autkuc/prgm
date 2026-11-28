#include "internal.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define ROOTS_XATTR_KEY "user.prgm.roots"

int prgm_roots_get(char *buf, size_t max_len, size_t *out_len) {
    const char *home = getenv("HOME");
    if (!home || !*home) return PRGM_ERR_NOT_FOUND;

    ptrdiff_t n = prgm_xattr_get(home, ROOTS_XATTR_KEY, buf, max_len > 0 ? max_len - 1 : 0);
    if (n < 0) return PRGM_ERR_NOT_FOUND;
    if ((size_t)n >= max_len) return PRGM_ERR_NOMEM;
    buf[n] = '\0';
    if (out_len) *out_len = (size_t)n;
    return PRGM_OK;
}

int prgm_roots_put(const char *buf, size_t len) {
    const char *home = getenv("HOME");
    if (!home || !*home) return PRGM_ERR_NOT_FOUND;

    if (len == 0) {
        int rc = prgm_xattr_remove(home, ROOTS_XATTR_KEY);
        if (rc != 0 && errno != ENODATA
#ifdef ENOATTR
            && errno != ENOATTR
#endif
        ) return PRGM_ERR_IO;
        return PRGM_OK;
    }
    return prgm_xattr_set(home, ROOTS_XATTR_KEY, buf, len) == 0 ? PRGM_OK : PRGM_ERR_IO;
}

static int validate_instance_name(const char *name) {
    return (prgm_validate_name(name) == PRGM_OK && !strchr(name, '='))
        ? PRGM_OK : PRGM_ERR_INVALID;
}

static int resolve_or_create_dir(int (*mkp)(const char *), const char *dir, char *out, size_t max_len) {
    if (!dir || !*dir)
        return PRGM_ERR_INVALID;
    struct stat st;
    if ((stat(dir, &st) != 0 || !S_ISDIR(st.st_mode)) && (!mkp || mkp(dir) != PRGM_OK))
        return PRGM_ERR_IO;
    char res[PATH_MAX];
    const char *s = realpath(dir, res) ? res : dir;
    if (strlen(s) >= max_len)
        return PRGM_ERR_NOMEM;
    strcpy(out, s);
    return PRGM_OK;
}

prgm_ctx_t *prgm_ctx_new(void) {
    prgm_ctx_t *ctx = calloc(1, sizeof(prgm_ctx_t));
    if (ctx) ctx->ops = *prgm_ops_defaults();
    return ctx;
}

int prgm_ctx_set_root(prgm_ctx_t *ctx, const char *root_dir) {
    return ctx ? resolve_or_create_dir(ctx->ops.mkdir_p, root_dir, ctx->root, sizeof(ctx->root)) : PRGM_ERR_INVALID;
}

prgm_ctx_t *prgm_ctx_open(const char *root_dir) {
    prgm_ctx_t *ctx = prgm_ctx_new();
    if (ctx && prgm_ctx_set_root(ctx, root_dir) != PRGM_OK) {
        prgm_ctx_free(ctx);
        return NULL;
    }
    return ctx;
}

int prgm_ctx_set_instance(prgm_ctx_t *ctx, const char *name) {
    if (!ctx || validate_instance_name(name) != PRGM_OK)
        return PRGM_ERR_INVALID;

    char buf[65536];
    size_t len = 0;
    if (!ctx->ops.roots_get || ctx->ops.roots_get(buf, sizeof(buf), &len) != PRGM_OK || len == 0)
        return PRGM_ERR_NOT_FOUND;

    size_t nlen = strlen(name);
    char root[PATH_MAX] = {0};
    int found = 0;
    char *saveptr = NULL;
    for (char *line = strtok_r(buf, "\n", &saveptr); line; line = strtok_r(NULL, "\n", &saveptr)) {
        size_t l = strlen(line);
        if (l > 0 && line[l - 1] == '\r') line[--l] = '\0';
        if (strncmp(line, name, nlen) == 0 && line[nlen] == '=') {
            const char *val = line + nlen + 1;
            if (strlen(val) >= sizeof(root))
                return PRGM_ERR_NOMEM;
            strcpy(root, val);
            found = 1;
            break;
        }
    }
    return found ? prgm_ctx_set_root(ctx, root) : PRGM_ERR_NOT_FOUND;
}

prgm_ctx_t *prgm_ctx_open_instance(const char *name) {
    prgm_ctx_t *ctx = prgm_ctx_new();
    if (ctx && prgm_ctx_set_instance(ctx, name) != PRGM_OK) {
        prgm_ctx_free(ctx);
        return NULL;
    }
    return ctx;
}

const char *prgm_ctx_root(const prgm_ctx_t *ctx) {
    return (ctx && ctx->root[0]) ? ctx->root : NULL;
}

void prgm_ctx_free(prgm_ctx_t *ctx) {
    if (!ctx) return;
    prgm_ext_cleanup(ctx);
    free(ctx);
}

static int rewrite_roots(const char *name, const char *root) {
    if (validate_instance_name(name) != PRGM_OK)
        return PRGM_ERR_INVALID;

    char in_buf[65536];
    size_t in_len = 0;
    int has_roots = (prgm_roots_get(in_buf, sizeof(in_buf), &in_len) == PRGM_OK);
    if (!has_roots && !root)
        return PRGM_ERR_NOT_FOUND;

    char out_buf[65536];
    size_t out_len = 0;
    size_t nlen = strlen(name);
    int matched = 0;

    if (has_roots && in_len > 0) {
        char *saveptr = NULL;
        for (char *line = strtok_r(in_buf, "\n", &saveptr); line; line = strtok_r(NULL, "\n", &saveptr)) {
            size_t l = strlen(line);
            if (l > 0 && line[l - 1] == '\r') line[--l] = '\0';
            if (strncmp(line, name, nlen) == 0 && line[nlen] == '=') {
                matched = 1;
                if (root) {
                    int n = snprintf(out_buf + out_len, sizeof(out_buf) - out_len, "%s=%s\n", name, root);
                    if (n < 0 || (size_t)n >= sizeof(out_buf) - out_len) return PRGM_ERR_NOMEM;
                    out_len += (size_t)n;
                }
            } else {
                int n = snprintf(out_buf + out_len, sizeof(out_buf) - out_len, "%s\n", line);
                if (n < 0 || (size_t)n >= sizeof(out_buf) - out_len) return PRGM_ERR_NOMEM;
                out_len += (size_t)n;
            }
        }
    }

    if (root && !matched) {
        int n = snprintf(out_buf + out_len, sizeof(out_buf) - out_len, "%s=%s\n", name, root);
        if (n < 0 || (size_t)n >= sizeof(out_buf) - out_len) return PRGM_ERR_NOMEM;
        out_len += (size_t)n;
    }

    if (!root && !matched)
        return PRGM_ERR_NOT_FOUND;

    return prgm_roots_put(out_buf, out_len);
}

int prgm_instance_register(const char *name, const char *root_dir) {
    if (validate_instance_name(name) != PRGM_OK || !root_dir || strpbrk(root_dir, "\n\r"))
        return PRGM_ERR_INVALID;
    char res[PATH_MAX];
    int err = resolve_or_create_dir(prgm_mkdir_p, root_dir, res, sizeof(res));
    if (err != PRGM_OK) return err;
    return strpbrk(res, "\n\r") ? PRGM_ERR_INVALID : rewrite_roots(name, res);
}

int prgm_instance_unregister(const char *name) {
    return rewrite_roots(name, NULL);
}

int prgm_instance_list(prgm_instance_t **out, size_t *out_count) {
    if (!out || !out_count) return PRGM_ERR_INVALID;
    *out = NULL; *out_count = 0;

    char buf[65536];
    size_t len = 0;
    if (prgm_roots_get(buf, sizeof(buf), &len) != PRGM_OK || len == 0)
        return PRGM_OK;

    size_t cap = 0, count = 0;
    prgm_instance_t *items = NULL;

    char *saveptr = NULL;
    for (char *line = strtok_r(buf, "\n", &saveptr); line; line = strtok_r(NULL, "\n", &saveptr)) {
        size_t l = strlen(line);
        if (l > 0 && line[l - 1] == '\r') line[--l] = '\0';
        char *eq = strchr(line, '=');
        if (!eq || eq == line) continue;
        *eq = '\0';

        if (count >= cap && prgm_grow((void **)&items, &cap, sizeof(*items), 8) != PRGM_OK) {
            prgm_instance_list_free(items, count);
            return PRGM_ERR_NOMEM;
        }
        char *iname = strdup(line), *iroot = strdup(eq + 1);
        if (!iname || !iroot) {
            free(iname); free(iroot);
            prgm_instance_list_free(items, count);
            return PRGM_ERR_NOMEM;
        }
        items[count].name = iname;
        items[count].root = iroot;
        count++;
    }

    *out = items; *out_count = count;
    return PRGM_OK;
}

void prgm_instance_list_free(prgm_instance_t *items, size_t count) {
    if (!items) return;
    for (size_t i = 0; i < count; i++) {
        free(items[i].name);
        free(items[i].root);
    }
    free(items);
}
