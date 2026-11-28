#include "internal.h"
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static int default_project_resolve(prgm_ctx_t *ctx, const char *name, char *out_path, size_t max_len) {
    int (*val)(const char *) = (ctx && ctx->ops.validate_name) ? ctx->ops.validate_name : prgm_validate_name;
    if (!ctx || !ctx->root[0] || !name || !out_path || max_len == 0 || val(name) != PRGM_OK)
        return PRGM_ERR_INVALID;
    int n = snprintf(out_path, max_len, "%s/%s", ctx->root, name);
    return (n < 0 || (size_t)n >= max_len) ? PRGM_ERR_NOMEM : PRGM_OK;
}

static int default_project_exists(prgm_ctx_t *ctx, const char *name) {
    char path[PATH_MAX];
    int err = prgm_project_resolve(ctx, name, path, sizeof(path));
    if (err != PRGM_OK) return err;
    struct stat st;
    return (stat(path, &st) == 0 && S_ISDIR(st.st_mode)) ? 1 : 0;
}

static int default_project_create(prgm_ctx_t *ctx, const char *name) {
    char path[PATH_MAX];
    int err = prgm_project_resolve(ctx, name, path, sizeof(path));
    if (err != PRGM_OK) return err;
    return (mkdir(path, 0755) != 0) ? ((errno == EEXIST) ? PRGM_ERR_EXISTS : PRGM_ERR_IO) : PRGM_OK;
}

static int default_project_remove(prgm_ctx_t *ctx, const char *name) {
    char path[PATH_MAX];
    int err = prgm_project_resolve(ctx, name, path, sizeof(path));
    if (err != PRGM_OK) return err;
    struct stat st;
    if (stat(path, &st) != 0 || !S_ISDIR(st.st_mode)) return PRGM_ERR_NOT_FOUND;
    return (ctx->ops.rmtree ? ctx->ops.rmtree : prgm_rmtree)(path);
}

static int default_project_list(prgm_ctx_t *ctx, char ***out_names, size_t *out_count) {
    if (!ctx || !ctx->root[0] || !out_names || !out_count) return PRGM_ERR_INVALID;
    *out_names = NULL; *out_count = 0;

    DIR *d = opendir(ctx->root);
    if (!d) return PRGM_ERR_IO;

    size_t cap = 0, count = 0;
    char **names = NULL;

    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (!strcmp(ent->d_name, ".") || !strcmp(ent->d_name, "..")) continue;
        char sub[PATH_MAX];
        struct stat st;
        int n = snprintf(sub, sizeof(sub), "%s/%s", ctx->root, ent->d_name);
        if (n < 0 || (size_t)n >= sizeof(sub) || stat(sub, &st) != 0 || !S_ISDIR(st.st_mode))
            continue;

        if (count >= cap && prgm_grow((void **)&names, &cap, sizeof(char *), 16) != PRGM_OK) {
            prgm_project_list_free(names, count);
            closedir(d);
            return PRGM_ERR_NOMEM;
        }
        if (!(names[count] = strdup(ent->d_name))) {
            prgm_project_list_free(names, count);
            closedir(d);
            return PRGM_ERR_NOMEM;
        }
        count++;
    }
    closedir(d);

    if (count > 1) qsort(names, count, sizeof(char *), prgm_cmp_str);
    *out_names = names; *out_count = count;
    return PRGM_OK;
}

const prgm_ops_t *prgm_ops_defaults(void) {
    static const prgm_ops_t defaults = {
        .project_create  = default_project_create,
        .project_remove  = default_project_remove,
        .project_resolve = default_project_resolve,
        .project_exists  = default_project_exists,
        .project_list    = default_project_list,
        .roots_get       = prgm_roots_get,
        .roots_put       = prgm_roots_put,
        .validate_name   = prgm_validate_name,
        .mkdir_p         = prgm_mkdir_p,
        .rmtree          = prgm_rmtree,
    };
    return &defaults;
}

prgm_ops_t *prgm_ctx_ops(prgm_ctx_t *ctx) { return ctx ? &ctx->ops : NULL; }

int prgm_project_resolve(prgm_ctx_t *ctx, const char *name, char *out_path, size_t max_len) {
    return (ctx && ctx->ops.project_resolve) ? ctx->ops.project_resolve(ctx, name, out_path, max_len) : PRGM_ERR_INVALID;
}
int prgm_project_exists(prgm_ctx_t *ctx, const char *name) {
    return (ctx && ctx->ops.project_exists) ? ctx->ops.project_exists(ctx, name) : PRGM_ERR_INVALID;
}
int prgm_project_create(prgm_ctx_t *ctx, const char *name) {
    return (ctx && ctx->ops.project_create) ? ctx->ops.project_create(ctx, name) : PRGM_ERR_INVALID;
}
int prgm_project_remove(prgm_ctx_t *ctx, const char *name) {
    return (ctx && ctx->ops.project_remove) ? ctx->ops.project_remove(ctx, name) : PRGM_ERR_INVALID;
}
int prgm_project_list(prgm_ctx_t *ctx, char ***out_names, size_t *out_count) {
    return (ctx && ctx->ops.project_list) ? ctx->ops.project_list(ctx, out_names, out_count) : PRGM_ERR_INVALID;
}

void prgm_project_list_free(char **names, size_t count) {
    if (!names) return;
    for (size_t i = 0; i < count; i++) free(names[i]);
    free(names);
}