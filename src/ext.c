#define _DEFAULT_SOURCE
#define _POSIX_C_SOURCE 200809L

#include "internal.h"
#include <dirent.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

const char *prgm_ctx_last_error(const prgm_ctx_t *ctx) {
    return (ctx && ctx->last_error[0]) ? ctx->last_error : NULL;
}

/* Commands */

const prgm_cmd_t *prgm_cmd_find(const prgm_ctx_t *ctx, const char *name) {
    if (!ctx || !name) return NULL;
    for (size_t i = 0; i < ctx->plugin_count; i++) {
        const prgm_plugin_desc_t *d = &ctx->plugins[i].desc;
        for (size_t j = 0; j < d->command_count; j++) {
            if (!strcmp(d->commands[j].name, name)) return &d->commands[j];
        }
    }
    return NULL;
}

int prgm_cmd_dispatch(prgm_ctx_t *ctx, const char *name, int argc, char **argv) {
    if (!ctx || !name || argc < 0 || (argc > 0 && !argv)) return PRGM_ERR_INVALID;
    const prgm_cmd_t *cmd = prgm_cmd_find(ctx, name);
    return cmd ? cmd->handler(ctx, argc, argv, cmd->userdata) : PRGM_ERR_NOT_FOUND;
}

size_t prgm_cmd_count(const prgm_ctx_t *ctx) {
    size_t n = 0;
    for (size_t i = 0; ctx && i < ctx->plugin_count; i++) n += ctx->plugins[i].desc.command_count;
    return n;
}

const prgm_cmd_t *prgm_cmd_at(const prgm_ctx_t *ctx, size_t index) {
    for (size_t i = 0; ctx && i < ctx->plugin_count; i++) {
        size_t n = ctx->plugins[i].desc.command_count;
        if (index < n) return &ctx->plugins[i].desc.commands[index];
        index -= n;
    }
    return NULL;
}

/* Plugins */

size_t prgm_plugin_count(const prgm_ctx_t *ctx) { return ctx ? ctx->plugin_count : 0; }

const prgm_plugin_desc_t *prgm_plugin_at(const prgm_ctx_t *ctx, size_t index) {
    return (ctx && index < ctx->plugin_count) ? &ctx->plugins[index].desc : NULL;
}

const prgm_plugin_desc_t *prgm_plugin_find(const prgm_ctx_t *ctx, const char *name) {
    if (!ctx || !name) return NULL;
    for (size_t i = 0; i < ctx->plugin_count; i++) {
        if (!strcmp(ctx->plugins[i].desc.name, name)) return &ctx->plugins[i].desc;
    }
    return NULL;
}

static void destroy_plugin(prgm_ctx_t *ctx, prgm_plugin_entry_t *e) {
    if (e->desc.fini) e->desc.fini(ctx);
    if (e->dl_handle) dlclose(e->dl_handle);
}

static int add_plugin(prgm_ctx_t *ctx, const prgm_plugin_desc_t *d, void *dl_h) {
    if (!d->name || !*d->name) return PRGM_ERR_INVALID;
    if (d->abi_version != PRGM_ABI_VERSION) {
        prgm_ctx_set_error(ctx, "ABI mismatch (plugin %u, host %u)", d->abi_version, PRGM_ABI_VERSION);
        return PRGM_ERR_ABI;
    }
    if (prgm_plugin_find(ctx, d->name)) return PRGM_ERR_EXISTS;
    for (size_t i = 0; i < d->command_count; i++) {
        if (!d->commands[i].handler || !d->commands[i].name) return PRGM_ERR_INVALID;
        if (prgm_cmd_find(ctx, d->commands[i].name)) return PRGM_ERR_EXISTS;
    }
    if (ctx->plugin_count >= ctx->plugin_cap &&
        prgm_grow((void **)&ctx->plugins, &ctx->plugin_cap, sizeof(*ctx->plugins), 8) != PRGM_OK)
        return PRGM_ERR_NOMEM;

    if (d->init) {
        int rc = d->init(ctx);
        if (rc != PRGM_OK) {
            prgm_ctx_set_error(ctx, "init failed: %s", prgm_strerror(rc));
            return rc;
        }
    }
    ctx->plugins[ctx->plugin_count++] = (prgm_plugin_entry_t){ *d, dl_h };
    return PRGM_OK;
}

int prgm_plugin_register(prgm_ctx_t *ctx, const prgm_plugin_desc_t *desc) {
    return (ctx && desc) ? add_plugin(ctx, desc, NULL) : PRGM_ERR_INVALID;
}

int prgm_plugin_load(prgm_ctx_t *ctx, const char *path, unsigned int flags) {
    (void)flags;
    if (!ctx || !path || !*path) return PRGM_ERR_INVALID;
    dlerror();
    void *dl_h = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!dl_h) {
        const char *dle = dlerror();
        prgm_ctx_set_error(ctx, "%s", dle ? dle : "dlopen failed");
        return PRGM_ERR_MODULE;
    }
    dlerror();
    const prgm_plugin_desc_t *d = (const prgm_plugin_desc_t *)dlsym(dl_h, PRGM_PLUGIN_SYMBOL);
    if (!d || dlerror()) {
        prgm_ctx_set_error(ctx, "missing symbol '%s'", PRGM_PLUGIN_SYMBOL);
        dlclose(dl_h);
        return PRGM_ERR_MODULE;
    }
    int rc = add_plugin(ctx, d, dl_h);
    if (rc != PRGM_OK) dlclose(dl_h);
    return rc;
}

int prgm_plugin_load_dir(prgm_ctx_t *ctx, const char *dir_path, unsigned int flags) {
    if (!ctx || !dir_path || !*dir_path) return PRGM_ERR_INVALID;
    DIR *dir = opendir(dir_path);
    if (!dir) return PRGM_OK;

    char **paths = NULL;
    size_t count = 0, cap = 0;
    const size_t xlen = strlen(PRGM_PLUGIN_EXT);
    int err = PRGM_OK;

    struct dirent *ent;
    while ((ent = readdir(dir)) != NULL) {
        size_t nlen = strlen(ent->d_name);
        if (nlen <= xlen || strcmp(ent->d_name + nlen - xlen, PRGM_PLUGIN_EXT) != 0) continue;
        char full[PATH_MAX];
        if (snprintf(full, sizeof(full), "%s/%s", dir_path, ent->d_name) >= (int)sizeof(full)) continue;
        struct stat st;
        if (stat(full, &st) != 0 || !S_ISREG(st.st_mode)) continue;
        if (count >= cap && (err = prgm_grow((void **)&paths, &cap, sizeof(*paths), 8)) != PRGM_OK) break;
        if (!(paths[count] = strdup(full))) { err = PRGM_ERR_NOMEM; break; }
        count++;
    }
    closedir(dir);

    if (err == PRGM_OK && count > 1) qsort(paths, count, sizeof(*paths), prgm_cmp_str);
    for (size_t i = 0; i < count; i++) {
        if (err == PRGM_OK) {
            int rc = prgm_plugin_load(ctx, paths[i], flags);
            if (rc != PRGM_OK && (flags & PRGM_LOAD_STRICT)) err = rc;
        }
        free(paths[i]);
    }
    free(paths);
    return err;
}

int prgm_plugin_load_dirs(prgm_ctx_t *ctx, const char *const *dirs, size_t dir_count, unsigned int flags) {
    if (!ctx) return PRGM_ERR_INVALID;
    for (size_t i = 0; i < dir_count; i++) {
        if (!dirs[i] || !*dirs[i]) continue;
        int rc = prgm_plugin_load_dir(ctx, dirs[i], flags);
        if (rc != PRGM_OK && (flags & PRGM_LOAD_STRICT)) return rc;
    }
    return PRGM_OK;
}

int prgm_plugin_unload(prgm_ctx_t *ctx, const char *name) {
    if (!ctx || !name || !*name) return PRGM_ERR_INVALID;
    for (size_t i = 0; i < ctx->plugin_count; i++) {
        if (!strcmp(ctx->plugins[i].desc.name, name)) {
            destroy_plugin(ctx, &ctx->plugins[i]);
            memmove(&ctx->plugins[i], &ctx->plugins[i + 1], (--ctx->plugin_count - i) * sizeof(*ctx->plugins));
            return PRGM_OK;
        }
    }
    return PRGM_ERR_NOT_FOUND;
}

void prgm_ext_cleanup(prgm_ctx_t *ctx) {
    if (!ctx) return;
    for (size_t i = ctx->plugin_count; i > 0; i--) destroy_plugin(ctx, &ctx->plugins[i - 1]);
    free(ctx->plugins);
    ctx->plugins = NULL;
    ctx->plugin_count = ctx->plugin_cap = 0;
}