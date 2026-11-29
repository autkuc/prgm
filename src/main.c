#define _DEFAULT_SOURCE
#define _POSIX_C_SOURCE 200809L

#include "internal.h"
#include <ctype.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

static int cmd_create(prgm_ctx_t *c, int ac, char **av, void *u)  { (void)u; return ac == 1 ? prgm_project_create(c, av[0]) : PRGM_ERR_INVALID; }
static int cmd_rm(prgm_ctx_t *c, int ac, char **av, void *u)      { (void)u; return ac == 1 ? prgm_project_remove(c, av[0]) : PRGM_ERR_INVALID; }

static int cmd_resolve(prgm_ctx_t *c, int ac, char **av, void *u) {
    (void)u;
    if (ac != 1) return PRGM_ERR_INVALID;
    char path[PATH_MAX];
    int err = prgm_project_resolve(c, av[0], path, sizeof(path));
    if (err == PRGM_OK) puts(path);
    return err;
}

static int cmd_list(prgm_ctx_t *c, int ac, char **av, void *u) {
    (void)av; (void)u;
    if (ac != 0) return PRGM_ERR_INVALID;
    char **names = NULL; size_t count = 0;
    int err = prgm_project_list(c, &names, &count);
    if (err != PRGM_OK) return err;
    for (size_t i = 0; i < count; i++) puts(names[i]);
    prgm_project_list_free(names, count);
    return PRGM_OK;
}

static size_t edit_dist(const char *a, const char *b) {
    size_t la = strlen(a), lb = strlen(b);
    if (la > 64 || lb > 64) return 65;
    size_t d[65][65];
    for (size_t i = 0; i <= la; i++) d[i][0] = i;
    for (size_t j = 0; j <= lb; j++) d[0][j] = j;
    for (size_t i = 1; i <= la; i++) {
        for (size_t j = 1; j <= lb; j++) {
            int ca = tolower((unsigned char)a[i - 1]);
            int cb = tolower((unsigned char)b[j - 1]);
            size_t cost = (ca != cb);
            size_t m = d[i - 1][j] + 1;
            if (d[i][j - 1] + 1 < m) m = d[i][j - 1] + 1;
            if (d[i - 1][j - 1] + cost < m) m = d[i - 1][j - 1] + cost;
            if (i > 1 && j > 1 &&
                ca == tolower((unsigned char)b[j - 2]) &&
                tolower((unsigned char)a[i - 2]) == cb &&
                d[i - 2][j - 2] + 1 < m)
                m = d[i - 2][j - 2] + 1;
            d[i][j] = m;
        }
    }
    return d[la][lb];
}

static const char *suggest_from(const char *input, const char *const *cands, size_t n) {
    const char *best = NULL;
    size_t best_d = 65;
    for (size_t i = 0; i < n; i++) {
        size_t len = strlen(cands[i]);
        size_t max_d = len <= 3 ? 1 : (len <= 6 ? 2 : 3);
        size_t d = edit_dist(input, cands[i]);
        if (d <= max_d && d < best_d) {
            best_d = d;
            best = cands[i];
        }
    }
    return best;
}

static const char *suggest_cmd(const prgm_ctx_t *ctx, const char *input) {
    const char *names[128];
    size_t n = prgm_cmd_count(ctx);
    if (n > 128) n = 128;
    for (size_t i = 0; i < n; i++) names[i] = prgm_cmd_at(ctx, i)->name;
    return suggest_from(input, names, n);
}

static void unknown_item(const char *kind, const char *input, const char *hint) {
    fprintf(stderr, "prgm: unknown %s '%s'\n", kind, input);
    if (hint) fprintf(stderr, "did you mean '%s'?\n", hint);
}

static int cmd_instance(prgm_ctx_t *c, int argc, char **argv, void *u) {
    (void)c; (void)u;
    if (argc < 1) return PRGM_ERR_INVALID;
    const char *sub = argv[0];
    if (!strcmp(sub, "add"))  return argc == 3 ? prgm_instance_register(argv[1], argv[2]) : PRGM_ERR_INVALID;
    if (!strcmp(sub, "rm"))   return argc == 2 ? prgm_instance_unregister(argv[1]) : PRGM_ERR_INVALID;
    if (!strcmp(sub, "list")) {
        if (argc != 1) return PRGM_ERR_INVALID;
        prgm_instance_t *it = NULL; size_t count = 0;
        int err = prgm_instance_list(&it, &count);
        if (err != PRGM_OK) return err;
        for (size_t i = 0; i < count; i++) printf("%s -> %s\n", it[i].name, it[i].root);
        prgm_instance_list_free(it, count);
        return PRGM_OK;
    }
    static const char *const subs[] = {"add", "rm", "list"};
    unknown_item("subcommand", sub, suggest_from(sub, subs, 3));
    return PRGM_ERR_INVALID;
}

static int cmd_plugin(prgm_ctx_t *c, int argc, char **argv, void *u) {
    (void)u;
    if (argc < 1) return PRGM_ERR_INVALID;
    if (!strcmp(argv[0], "list")) {
        size_t count = prgm_plugin_count(c);
        printf("%-11s %-8s %s\n", "NAME", "VERSION", "SUMMARY");
        for (size_t i = 0; i < count; i++) {
            const prgm_plugin_desc_t *d = prgm_plugin_at(c, i);
            if (d && strcmp(d->name, "core") != 0)
                printf("%-11s %-8s %s\n", d->name, d->version ? d->version : "-", d->summary ? d->summary : "-");
        }
        return PRGM_OK;
    }
    if (!strcmp(argv[0], "info")) {
        if (argc < 2) return PRGM_ERR_INVALID;
        const prgm_plugin_desc_t *d = prgm_plugin_find(c, argv[1]);
        if (!d) { fprintf(stderr, "prgm: plugin '%s' not found\n", argv[1]); return PRGM_ERR_NOT_FOUND; }
        printf("Name:    %s\nVersion: %s\n", d->name, d->version ? d->version : "-");
        if (d->author)  printf("Author:  %s\n", d->author);
        if (d->license) printf("License: %s\n", d->license);
        if (d->summary) printf("Summary: %s\n", d->summary);
        return PRGM_OK;
    }
    static const char *const subs[] = {"list", "info"};
    unknown_item("subcommand", argv[0], suggest_from(argv[0], subs, 2));
    return PRGM_ERR_INVALID;
}

static void print_usage(FILE *s, const prgm_ctx_t *ctx) {
    fprintf(s,
        "usage: prgm [options] <command> [args...]\n\n"
        "options:\n"
        "  -i, --instance <name>       use named instance\n"
        "  -r, --root <path>           use explicit root directory\n"
        "  -m, --plugin <path>         load a plugin (.so/.dylib/.dll); repeatable\n"
        "  -M, --plugin-dir <dir>      load plugins from directory; repeatable\n"
        "      --no-plugins            skip auto-loading default plugin directories\n"
        "  -v, --version               print version and ABI version numbers\n"
        "  -h, --help                  show this help\n");
    for (size_t i = 0; i < ctx->plugin_count; i++) {
        const prgm_plugin_desc_t *d = &ctx->plugins[i].desc;
        if (!d->command_count) continue;
        fprintf(s, !strcmp(d->name, "core") ? "\nbuilt-in commands:\n" : "\nplugin commands (%s):\n", d->name);
        for (size_t j = 0; j < d->command_count; j++)
            fprintf(s, "  %-30s %s\n", d->commands[j].usage, d->commands[j].summary ? d->commands[j].summary : "");
    }
}

static void print_cmd_help(const prgm_cmd_t *cmd) {
    printf("usage: prgm %s\n", cmd->usage ? cmd->usage : cmd->name);
    const char *desc = (cmd->description && *cmd->description) ? cmd->description : cmd->summary;
    if (desc && *desc) printf("\n%s\n", desc);
}

static int cmd_help(prgm_ctx_t *c, int argc, char **argv, void *u) {
    (void)u;
    if (argc == 0) { print_usage(stdout, c); return PRGM_OK; }
    if (argc > 1) return PRGM_ERR_INVALID;
    const prgm_cmd_t *cmd = prgm_cmd_find(c, argv[0]);
    if (!cmd) { unknown_item("command", argv[0], suggest_cmd(c, argv[0])); return PRGM_ERR_NOT_FOUND; }
    print_cmd_help(cmd);
    return PRGM_OK;
}

static int register_builtins(prgm_ctx_t *ctx) {
    static const prgm_cmd_t builtins[] = {
        {
            "create", "create <name>", "create a project", cmd_create, NULL, PRGM_CMD_NONE,
            "Create a new project directory within the resolved workspace root."
        },
        {
            "rm", "rm <name>", "remove a project", cmd_rm, NULL, PRGM_CMD_NONE,
            "Recursively delete a project directory within the workspace root."
        },
        {
            "resolve", "resolve <name>", "print project path", cmd_resolve, NULL, PRGM_CMD_NONE,
            "Print the absolute filesystem path for the given project."
        },
        {
            "list", "list", "list projects", cmd_list, NULL, PRGM_CMD_NONE,
            "List all project directories under the active workspace root."
        },
        {
            "instance", "instance <add|rm|list> [args]", "manage named instances", cmd_instance, NULL, PRGM_CMD_NO_CTX,
            "Manage named instances stored in user.prgm.roots on $HOME.\n\n"
            "subcommands:\n"
            "  add <name> <path>  register instance (use 'default' for fallback root)\n"
            "  rm <name>          unregister instance\n"
            "  list               list registered instances and target paths"
        },
        {
            "plugin", "plugin <list|info> [name]", "manage plugins", cmd_plugin, NULL, PRGM_CMD_NO_CTX,
            "Inspect loaded shared-object plugins.\n\n"
            "subcommands:\n"
            "  list               list loaded plugins, versions, and summaries\n"
            "  info <name>        display metadata for a loaded plugin"
        },
        {
            "help", "help [command]", "display command help", cmd_help, NULL, PRGM_CMD_NO_CTX,
            "Display general usage or help for a specific command."
        },
    };
    static const prgm_plugin_desc_t core_plugin = {
        PRGM_PLUGIN_HEADER, .name = "core",
        .commands = builtins, .command_count = PRGM_PLUGIN_ARRAY_LEN(builtins),
    };
    return prgm_plugin_register(ctx, &core_plugin);
}

static int load_default_plugins(prgm_ctx_t *ctx) {
    const char *dirs[2];
    size_t n = 0;
#ifdef PRGM_LOCAL_PLUGIN_DIR
    dirs[n++] = PRGM_LOCAL_PLUGIN_DIR;
#endif
#ifdef PRGM_SYSTEM_PLUGIN_DIR
    dirs[n++] = PRGM_SYSTEM_PLUGIN_DIR;
#endif
    return prgm_plugin_load_dirs(ctx, dirs, n, PRGM_LOAD_DEFAULT);
}

static int resolve_cwd_or_default(prgm_ctx_t *ctx) {
    char cwd[PATH_MAX];
    if (getcwd(cwd, sizeof(cwd))) {
        prgm_instance_t *items = NULL;
        size_t count = 0, best_len = 0;
        if (prgm_instance_list(&items, &count) == PRGM_OK) {
            const char *best = NULL;
            for (size_t i = 0; i < count; i++) {
                size_t len = strlen(items[i].root);
                if (len > best_len && !strncmp(cwd, items[i].root, len) &&
                    (cwd[len] == '\0' || cwd[len] == '/' || (len == 1 && items[i].root[0] == '/'))) {
                    best = items[i].root;
                    best_len = len;
                }
            }
            int rc = best ? prgm_ctx_set_root(ctx, best) : PRGM_ERR_NOT_FOUND;
            prgm_instance_list_free(items, count);
            if (best) return rc;
        }
    }
    return prgm_ctx_set_instance(ctx, "default");
}

int main(int argc, char **argv) {
    const char *inst = NULL, *root = NULL;
    int no_plugins = 0, show_help = 0;
    const char *extra_mods[64], *extra_dirs[64];
    size_t n_mods = 0, n_dirs = 0;

    int i = 1;
    while (i < argc && argv[i][0] == '-') {
        const char *o = argv[i];
        if (!strcmp(o, "--")) { i++; break; }
        if (!strcmp(o, "-i") || !strcmp(o, "--instance")) {
            if (++i >= argc) { fprintf(stderr, "prgm: '%s' requires an argument\n", o); return 1; }
            inst = argv[i];
        } else if (!strcmp(o, "-r") || !strcmp(o, "--root")) {
            if (++i >= argc) { fprintf(stderr, "prgm: '%s' requires an argument\n", o); return 1; }
            root = argv[i];
        } else if (!strcmp(o, "-m") || !strcmp(o, "--plugin")) {
            if (++i >= argc || n_mods >= 64) { fprintf(stderr, "prgm: invalid '%s'\n", o); return 1; }
            extra_mods[n_mods++] = argv[i];
        } else if (!strcmp(o, "-M") || !strcmp(o, "--plugin-dir")) {
            if (++i >= argc || n_dirs >= 64) { fprintf(stderr, "prgm: invalid '%s'\n", o); return 1; }
            extra_dirs[n_dirs++] = argv[i];
        } else if (!strcmp(o, "--no-plugins")) no_plugins = 1;
        else if (!strcmp(o, "-h") || !strcmp(o, "--help")) show_help = 1;
        else if (!strcmp(o, "-v") || !strcmp(o, "--version")) {
            printf("prgm %d.%d.%d (abi %u)\n", PRGM_VERSION_MAJOR, PRGM_VERSION_MINOR, PRGM_VERSION_PATCH, prgm_abi_version());
            return 0;
        } else {
            static const char *const opts[] = {
                "--instance", "--root", "--plugin", "--plugin-dir", "--no-plugins", "--version", "--help"
            };
            unknown_item("option", o, suggest_from(o, opts, 7));
            return 1;
        }
        i++;
    }

    prgm_ctx_t *ctx = prgm_ctx_new();
    if (!ctx || register_builtins(ctx) != PRGM_OK) {
        fprintf(stderr, "prgm: initialization failed\n");
        prgm_ctx_free(ctx);
        return 1;
    }

    int err = no_plugins ? PRGM_OK : load_default_plugins(ctx);
    for (size_t j = 0; err == PRGM_OK && j < n_dirs; j++) err = prgm_plugin_load_dir(ctx, extra_dirs[j], PRGM_LOAD_DEFAULT);
    for (size_t j = 0; err == PRGM_OK && j < n_mods; j++) err = prgm_plugin_load(ctx, extra_mods[j], PRGM_LOAD_STRICT);

    if (err != PRGM_OK) {
        const char *last = prgm_ctx_last_error(ctx);
        fprintf(stderr, "prgm: plugin load failed: %s%s%s\n", prgm_strerror(err), last ? " - " : "", last ? last : "");
        prgm_ctx_free(ctx);
        return 1;
    }

    if (show_help || i >= argc) {
        print_usage(show_help ? stdout : stderr, ctx);
        prgm_ctx_free(ctx);
        return show_help ? 0 : 1;
    }

    const char *cmd_name = argv[i++];
    const prgm_cmd_t *cmd = prgm_cmd_find(ctx, cmd_name);
    if (!cmd) {
        unknown_item("command", cmd_name, suggest_cmd(ctx, cmd_name));
        prgm_ctx_free(ctx);
        return 1;
    }

    int sub_c = argc - i;
    char **sub_v = argv + i;
    if (sub_c >= 1 && (!strcmp(sub_v[0], "--help") || !strcmp(sub_v[0], "-h"))) {
        print_cmd_help(cmd);
        prgm_ctx_free(ctx);
        return 0;
    }
    if (!(cmd->flags & PRGM_CMD_NO_CTX)) {
        if (root) err = prgm_ctx_set_root(ctx, root);
        else if (inst) err = prgm_ctx_set_instance(ctx, inst);
        else err = resolve_cwd_or_default(ctx);
        if (err != PRGM_OK) {
            fprintf(stderr, "prgm: failed to resolve root directory (specify --root or --instance)\n");
            prgm_ctx_free(ctx);
            return 1;
        }
    }

    err = prgm_cmd_dispatch(ctx, cmd_name, sub_c, sub_v);
    prgm_ctx_free(ctx);
    if (err != PRGM_OK) {
        fprintf(stderr, "prgm: %s\n", prgm_strerror(err));
        if (err == PRGM_ERR_INVALID && cmd->usage) fprintf(stderr, "usage: prgm %s\n", cmd->usage);
        return 1;
    }
    return 0;
}