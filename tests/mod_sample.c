#include "prgm.h"
#include <stdio.h>

static int (*prev_create)(prgm_ctx_t *, const char *);

static int cmd_hello(prgm_ctx_t *ctx, int argc, char **argv, void *userdata) {
    (void)ctx;
    (void)userdata;
    for (int i = 0; i < argc; i++)
        printf("hello:%s\n", argv[i]);
    return PRGM_OK;
}

static int wrapped_create(prgm_ctx_t *ctx, const char *name) {
    int rc = prev_create(ctx, name);
    if (rc != PRGM_OK) return rc;
    char path[4096], marker[4096 + 32];
    if (prgm_project_resolve(ctx, name, path, sizeof(path)) == PRGM_OK) {
        snprintf(marker, sizeof(marker), "%s/.created_by_mod", path);
        FILE *f = fopen(marker, "w");
        if (!f) return PRGM_ERR_IO;
        fputs("ok\n", f);
        fclose(f);
    }
    return PRGM_OK;
}

static int sample_init(prgm_ctx_t *ctx) {
    prgm_ops_t *ops = prgm_ctx_ops(ctx);
    prev_create = ops->project_create;
    ops->project_create = wrapped_create;
    return PRGM_OK;
}

static void sample_fini(prgm_ctx_t *ctx) {
    prgm_ops_t *ops = prgm_ctx_ops(ctx);
    if (ops && ops->project_create == wrapped_create)
        ops->project_create = prev_create;
}

static const prgm_cmd_t sample_cmds[] = {
    { "hello", "hello [args...]", "sample module command", cmd_hello, NULL, PRGM_CMD_NO_CTX, NULL }
};

PRGM_PLUGIN_EXPORT({
    PRGM_PLUGIN_HEADER,
    .name          = "sample",
    .version       = "0.1.0",
    .summary       = "sample test plugin",
    .commands      = sample_cmds,
    .command_count = PRGM_PLUGIN_ARRAY_LEN(sample_cmds),
    .init          = sample_init,
    .fini          = sample_fini
});