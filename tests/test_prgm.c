/*
THIS IS A GENERATED FILE FOR FUNCTIONALITY TESTING
*/

#define _XOPEN_SOURCE 700
#include "prgm.h"
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static void rm_rf(const char *path) {
    char cmd[4096];
    snprintf(cmd, sizeof(cmd), "rm -rf '%s'", path);
    (void)system(cmd);
}

static void test_crud(void) {
    assert(prgm_abi_version() == PRGM_ABI_VERSION);

    char test_root[] = "/tmp/prgm_test_root_XXXXXX";
    assert(mkdtemp(test_root) != NULL);

    prgm_ctx_t *ctx = prgm_ctx_open(test_root);
    assert(ctx != NULL);
    assert(strcmp(prgm_ctx_root(ctx), test_root) == 0);

    /* Validation */
    assert(prgm_project_create(ctx, "../bad") == PRGM_ERR_INVALID);
    assert(prgm_project_create(ctx, "sub/dir") == PRGM_ERR_INVALID);
    assert(prgm_project_create(ctx, ".") == PRGM_ERR_INVALID);
    assert(prgm_project_create(ctx, "..") == PRGM_ERR_INVALID);

    /* Create & exists */
    assert(prgm_project_create(ctx, "proj_a") == PRGM_OK);
    assert(prgm_project_exists(ctx, "proj_a") == 1);
    assert(prgm_project_exists(ctx, "nonexistent") == 0);
    assert(prgm_project_create(ctx, "proj_a") == PRGM_ERR_EXISTS);
    assert(prgm_project_create(ctx, "proj_b") == PRGM_OK);

    /* Resolve */
    char path[4096];
    assert(prgm_project_resolve(ctx, "proj_a", path, sizeof(path)) == PRGM_OK);
    char expected[4096];
    snprintf(expected, sizeof(expected), "%s/proj_a", test_root);
    assert(strcmp(path, expected) == 0);

    /* List */
    char **names = NULL;
    size_t count = 0;
    assert(prgm_project_list(ctx, &names, &count) == PRGM_OK);
    assert(count == 2);
    assert(strcmp(names[0], "proj_a") == 0);
    assert(strcmp(names[1], "proj_b") == 0);
    prgm_project_list_free(names, count);

    /* Remove */
    assert(prgm_project_remove(ctx, "proj_b") == PRGM_OK);
    assert(prgm_project_exists(ctx, "proj_b") == 0);

    /* Non-directory root path must fail */
    char reg_file[] = "/tmp/prgm_reg_file_XXXXXX";
    int fd = mkstemp(reg_file);
    assert(fd >= 0);
    close(fd);
    assert(prgm_ctx_open(reg_file) == NULL);
    unlink(reg_file);

    prgm_ctx_free(ctx);
    rm_rf(test_root);
}

static void test_instance_management(void) {
    char fake_home[] = "/tmp/prgm_fake_home_XXXXXX";
    assert(mkdtemp(fake_home) != NULL);
    setenv("HOME", fake_home, 1);
    unsetenv("XDG_CONFIG_HOME");

    assert(prgm_instance_register("work", "/tmp/prgm_work_root") == PRGM_OK);
    assert(prgm_instance_register("personal", "/tmp/prgm_personal_root") == PRGM_OK);
    assert(prgm_instance_register("bad=name", "/tmp/prgm_work_root") == PRGM_ERR_INVALID);
    assert(prgm_instance_register("bad_nl", "/tmp/bad\nfake=/evil") == PRGM_ERR_INVALID);
    assert(prgm_instance_register("bad_cr", "/tmp/bad\rfake=/evil") == PRGM_ERR_INVALID);

    /* Verify no XDG .config directory was created */
    char no_xdg[4096];
    snprintf(no_xdg, sizeof(no_xdg), "%s/.config", fake_home);
    assert(access(no_xdg, F_OK) != 0);

    prgm_instance_t *items = NULL;
    size_t count = 0;
    assert(prgm_instance_list(&items, &count) == PRGM_OK);
    assert(count == 2);
    assert(strcmp(items[0].name, "work") == 0);
    assert(strcmp(items[1].name, "personal") == 0);
    prgm_instance_list_free(items, count);

    prgm_ctx_t *ctx = prgm_ctx_open_instance("work");
    assert(ctx != NULL);
    assert(prgm_ctx_root(ctx) != NULL);
    prgm_ctx_free(ctx);

    assert(prgm_instance_unregister("work") == PRGM_OK);
    assert(prgm_ctx_open_instance("work") == NULL);
    assert(prgm_instance_unregister("personal") == PRGM_OK);
    assert(prgm_ctx_open_instance("personal") == NULL);

    items = NULL;
    count = 0;
    assert(prgm_instance_list(&items, &count) == PRGM_OK);
    assert(count == 0);

    rm_rf(fake_home);
    rm_rf("/tmp/prgm_work_root");
    rm_rf("/tmp/prgm_personal_root");
}

static int g_veto = 0;
static int (*g_prev_create)(prgm_ctx_t *, const char *) = NULL;
static int (*g_prev_remove)(prgm_ctx_t *, const char *) = NULL;
static unsigned int g_vtable_mask = 0;

static int v_create(prgm_ctx_t *ctx, const char *name) {
    if (g_veto) return PRGM_ERR_ABORTED;
    g_vtable_mask |= (1u << 0);
    int rc = g_prev_create(ctx, name);
    if (rc == PRGM_OK) g_vtable_mask |= (1u << 1);
    return rc;
}

static int v_remove(prgm_ctx_t *ctx, const char *name) {
    g_vtable_mask |= (1u << 2);
    int rc = g_prev_remove(ctx, name);
    if (rc == PRGM_OK) g_vtable_mask |= (1u << 3);
    return rc;
}

static int vtable_init(prgm_ctx_t *ctx) {
    prgm_ops_t *ops = prgm_ctx_ops(ctx);
    g_prev_create = ops->project_create;
    g_prev_remove = ops->project_remove;
    ops->project_create = v_create;
    ops->project_remove = v_remove;
    return PRGM_OK;
}

static void vtable_fini(prgm_ctx_t *ctx) {
    prgm_ops_t *ops = prgm_ctx_ops(ctx);
    if (ops->project_create == v_create) ops->project_create = g_prev_create;
    if (ops->project_remove == v_remove) ops->project_remove = g_prev_remove;
}

static void test_vtable(void) {
    char test_root[] = "/tmp/prgm_hook_root_XXXXXX";
    assert(mkdtemp(test_root) != NULL);
    prgm_ctx_t *ctx = prgm_ctx_open(test_root);
    assert(ctx != NULL);

    g_veto = 1;
    g_vtable_mask = 0;
    const prgm_plugin_desc_t p = {
        PRGM_PLUGIN_HEADER, .name = "test_vtable", .init = vtable_init, .fini = vtable_fini
    };
    assert(prgm_plugin_register(ctx, &p) == PRGM_OK);

    /* Veto prevents directory creation */
    assert(prgm_project_create(ctx, "vetoed") == PRGM_ERR_ABORTED);
    assert(prgm_project_exists(ctx, "vetoed") == 0);

    /* Disable veto and run create/remove lifecycle */
    g_veto = 0;
    assert(prgm_project_create(ctx, "alpha") == PRGM_OK);
    assert(prgm_project_remove(ctx, "alpha") == PRGM_OK);
    assert(g_vtable_mask == 0x0Fu);

    /* Unload restores defaults */
    assert(prgm_plugin_unload(ctx, "test_vtable") == PRGM_OK);
    assert(prgm_ctx_ops(ctx)->project_create == prgm_ops_defaults()->project_create);
    g_vtable_mask = 0;
    assert(prgm_project_create(ctx, "gamma") == PRGM_OK);
    assert(g_vtable_mask == 0);

    /* NULL-slot safety */
    prgm_ctx_ops(ctx)->project_create = NULL;
    assert(prgm_project_create(ctx, "null_safe") == PRGM_ERR_INVALID);

    prgm_ctx_free(ctx);
    rm_rf(test_root);
}

static int custom_cmd_cb(prgm_ctx_t *ctx, int argc, char **argv, void *ud) {
    (void)ctx;
    int *sum = ud;
    *sum += argc;
    for (int i = 0; i < argc; i++)
        *sum += (int)strlen(argv[i]);
    return PRGM_OK;
}

static void test_commands(void) {
    prgm_ctx_t *ctx = prgm_ctx_new();
    assert(ctx != NULL);
    assert(prgm_ctx_root(ctx) == NULL);

    int acc = 0;
    const prgm_cmd_t cmd = {
        .name = "sumlen",
        .usage = "sumlen <arg>...",
        .summary = "accumulate arg lengths",
        .handler = custom_cmd_cb,
        .userdata = &acc,
        .flags = PRGM_CMD_NO_CTX
    };
    const prgm_plugin_desc_t p = {
        PRGM_PLUGIN_HEADER, .name = "test_cmds", .commands = &cmd, .command_count = 1
    };
    assert(prgm_plugin_register(ctx, &p) == PRGM_OK);
    assert(prgm_plugin_register(ctx, &p) == PRGM_ERR_EXISTS);
    assert(prgm_cmd_count(ctx) == 1);
    assert(prgm_cmd_find(ctx, "sumlen") != NULL);
    assert(prgm_cmd_at(ctx, 0) == prgm_cmd_find(ctx, "sumlen"));

    char *args[] = { "ab", "cde" };
    assert(prgm_cmd_dispatch(ctx, "sumlen", 1, NULL) == PRGM_ERR_INVALID);
    assert(prgm_cmd_dispatch(ctx, "missing", 1, args) == PRGM_ERR_NOT_FOUND);
    assert(prgm_cmd_dispatch(ctx, "sumlen", 2, args) == PRGM_OK);
    assert(acc == 7);

    assert(prgm_plugin_unload(ctx, "test_cmds") == PRGM_OK);
    assert(prgm_cmd_count(ctx) == 0);
    assert(prgm_plugin_unload(ctx, "test_cmds") == PRGM_ERR_NOT_FOUND);

    prgm_ctx_free(ctx);
}

static void test_modules(const char *sample_so, const char *bad_abi_so, const char *cli_bin) {
    char test_root[] = "/tmp/prgm_mod_root_XXXXXX";
    assert(mkdtemp(test_root) != NULL);

    char abs_sample[4096], abs_bad_abi[4096];
    assert(realpath(sample_so, abs_sample) != NULL);
    assert(realpath(bad_abi_so, abs_bad_abi) != NULL);

    /* Direct module load + ABI check + duplicate check */
    prgm_ctx_t *ctx = prgm_ctx_open(test_root);
    assert(ctx != NULL);
    assert(prgm_plugin_load(ctx, abs_bad_abi, PRGM_LOAD_STRICT) == PRGM_ERR_ABI);
    assert(prgm_plugin_load(ctx, abs_sample, PRGM_LOAD_STRICT) == PRGM_OK);
    assert(prgm_plugin_load(ctx, abs_sample, PRGM_LOAD_STRICT) == PRGM_ERR_EXISTS);
    assert(prgm_plugin_find(ctx, "sample") != NULL);

    /* Module registered command & hook */
    assert(prgm_cmd_find(ctx, "hello") != NULL);
    char *hello_args[] = { "world" };
    assert(prgm_cmd_dispatch(ctx, "hello", 1, hello_args) == PRGM_OK);
    assert(prgm_project_create(ctx, "modproj") == PRGM_OK);

    char marker[4096];
    snprintf(marker, sizeof(marker), "%s/modproj/.created_by_mod", test_root);
    struct stat st;
    assert(stat(marker, &st) == 0);
    prgm_ctx_free(ctx);

    /* Drop-in directory loading via symlink */
    char mod_dir[] = "/tmp/prgm_mod_dir_XXXXXX";
    assert(mkdtemp(mod_dir) != NULL);
    char link_path[4096];
    snprintf(link_path, sizeof(link_path), "%s/01_sample.so", mod_dir);
    assert(symlink(abs_sample, link_path) == 0);

    ctx = prgm_ctx_new();
    assert(ctx != NULL);
    assert(prgm_plugin_load_dir(ctx, mod_dir, PRGM_LOAD_DEFAULT) == PRGM_OK);
    assert(prgm_plugin_count(ctx) == 1);
    assert(prgm_cmd_find(ctx, "hello") != NULL);
    prgm_ctx_free(ctx);

    /* CLI integration with drop-in module */
    pid_t pid = fork();
    assert(pid >= 0);
    if (pid == 0) {
        freopen("/dev/null", "w", stdout);
        execl(cli_bin, cli_bin, "--no-plugins", "-M", mod_dir, "hello", "cli", (char *)NULL);
        _exit(127);
    }
    int status = 0;
    assert(waitpid(pid, &status, 0) == pid);
    assert(WIFEXITED(status) && WEXITSTATUS(status) == 0);

    /* CLI missing option argument exits non-zero */
    pid = fork();
    assert(pid >= 0);
    if (pid == 0) {
        freopen("/dev/null", "w", stderr);
        execl(cli_bin, cli_bin, "-i", (char *)NULL);
        _exit(127);
    }
    status = 0;
    assert(waitpid(pid, &status, 0) == pid);
    assert(WIFEXITED(status) && WEXITSTATUS(status) != 0);

    rm_rf(mod_dir);
    rm_rf(test_root);
}

static void write_ustar_entry(const char *tar_path, const char *name,
                              char typeflag, const char *linkname) {
    unsigned char buf[1536];
    memset(buf, 0, sizeof(buf));
    snprintf((char *)buf, 100, "%s", name);
    snprintf((char *)buf + 100, 8, "0000644");
    snprintf((char *)buf + 108, 8, "0000000");
    snprintf((char *)buf + 116, 8, "0000000");
    snprintf((char *)buf + 124, 12, "00000000000");
    snprintf((char *)buf + 136, 12, "00000000000");
    memset(buf + 148, ' ', 8);
    buf[156] = (unsigned char)typeflag;
    if (linkname)
        snprintf((char *)buf + 157, 100, "%s", linkname);
    memcpy(buf + 257, "ustar\0", 6);
    memcpy(buf + 263, "00", 2);
    unsigned int sum = 0;
    for (int i = 0; i < 512; i++)
        sum += buf[i];
    snprintf((char *)buf + 148, 7, "%06o", sum);
    buf[155] = ' ';
    FILE *f = fopen(tar_path, "wb");
    assert(f != NULL);
    assert(fwrite(buf, 1, sizeof(buf), f) == sizeof(buf));
    fclose(f);
}

static void test_archive_module(const char *archive_so) {
    char test_root[] = "/tmp/prgm_arch_root_XXXXXX";
    assert(mkdtemp(test_root) != NULL);
    prgm_ctx_t *ctx = prgm_ctx_open(test_root);
    assert(ctx != NULL);

    assert(prgm_plugin_load(ctx, archive_so, PRGM_LOAD_STRICT) == PRGM_OK);
    assert(prgm_cmd_find(ctx, "pack") != NULL);
    assert(prgm_cmd_find(ctx, "unpack") != NULL);

    assert(prgm_project_create(ctx, "proj_a") == PRGM_OK);
    char path[4096];
    assert(prgm_project_resolve(ctx, "proj_a", path, sizeof(path)) == PRGM_OK);

    char file_path[4096 * 2];
    snprintf(file_path, sizeof(file_path), "%s/hello.txt", path);
    FILE *f = fopen(file_path, "w");
    assert(f != NULL);
    fputs("plain swe, zero metadata\n", f);
    fclose(f);

    snprintf(file_path, sizeof(file_path), "%s/.gitignore", path);
    f = fopen(file_path, "w");
    assert(f != NULL);
    fputs("*.o\n", f);
    fclose(f);

    char tar_path[4096];
    snprintf(tar_path, sizeof(tar_path), "%s/archive.tar.gz", test_root);
    char *pack_args[] = { "proj_a", tar_path };
    assert(prgm_cmd_dispatch(ctx, "pack", 2, pack_args) == PRGM_OK);

    char *unpack_args[] = { tar_path, "proj_fork" };
    assert(prgm_cmd_dispatch(ctx, "unpack", 2, unpack_args) == PRGM_OK);
    assert(prgm_project_exists(ctx, "proj_fork") == 1);

    char unpacked_file[4096];
    snprintf(unpacked_file, sizeof(unpacked_file), "%s/proj_fork/hello.txt", test_root);
    FILE *uf = fopen(unpacked_file, "r");
    assert(uf != NULL);
    char buf[128] = {0};
    assert(fgets(buf, sizeof(buf), uf) != NULL);
    fclose(uf);
    assert(strcmp(buf, "plain swe, zero metadata\n") == 0);

    snprintf(unpacked_file, sizeof(unpacked_file), "%s/proj_fork/.gitignore", test_root);
    uf = fopen(unpacked_file, "r");
    assert(uf != NULL);
    memset(buf, 0, sizeof(buf));
    assert(fgets(buf, sizeof(buf), uf) != NULL);
    fclose(uf);
    assert(strcmp(buf, "*.o\n") == 0);

    /* Hardlink and FIFO rejection */
    char bad_tar[4096];
    snprintf(bad_tar, sizeof(bad_tar), "%s/hardlink.tar", test_root);
    write_ustar_entry(bad_tar, "leak", '1', "/etc/passwd");
    char *hl_args[] = { bad_tar, "hl_proj" };
    assert(prgm_cmd_dispatch(ctx, "unpack", 2, hl_args) == PRGM_ERR_ARCHIVE);
    assert(prgm_project_exists(ctx, "hl_proj") == 0);

    snprintf(bad_tar, sizeof(bad_tar), "%s/fifo.tar", test_root);
    write_ustar_entry(bad_tar, "myfifo", '6', NULL);
    char *fifo_args[] = { bad_tar, "fifo_proj" };
    assert(prgm_cmd_dispatch(ctx, "unpack", 2, fifo_args) == PRGM_ERR_ARCHIVE);
    assert(prgm_project_exists(ctx, "fifo_proj") == 0);

    prgm_ctx_free(ctx);
    rm_rf(test_root);
}

static void test_dropin_plugin_folder(const char *sample_so, const char *cli_bin) {
    char plugin_dir[] = "/tmp/prgm_dropin_plugin_XXXXXX";
    assert(mkdtemp(plugin_dir) != NULL);

    char abs_sample[4096];
    assert(realpath(sample_so, abs_sample) != NULL);
    char link_path[4096 * 2];
    snprintf(link_path, sizeof(link_path), "%s/sample_plugin.so", plugin_dir);
    assert(symlink(abs_sample, link_path) == 0);

    pid_t pid = fork();
    assert(pid >= 0);
    if (pid == 0) {
        freopen("/dev/null", "w", stdout);
        execl(cli_bin, cli_bin, "-M", plugin_dir, "hello", "dropin", (char *)NULL);
        _exit(127);
    }
    int status = 0;
    assert(waitpid(pid, &status, 0) == pid);
    assert(WIFEXITED(status) && WEXITSTATUS(status) == 0);

    rm_rf(plugin_dir);
}

static void test_meta(const char *cli_bin) {
    char test_dir[] = "/tmp/prgm_meta_test_XXXXXX";
    assert(mkdtemp(test_dir) != NULL);

    char file1[1024];
    snprintf(file1, sizeof(file1), "%s/example.txt", test_dir);
    FILE *f = fopen(file1, "w");
    assert(f != NULL);
    fputs("content 1\n", f);
    fclose(f);

    /* 1. Basic save and load */
    uint32_t val = 0;
    assert(!meta_load(file1, &val));
    assert(meta_save(file1, 0x12345678) == 0);
    assert(meta_load(file1, &val));
    assert(val == 0x12345678);

    /* 2. Simulate IDE atomic save (new inode replaces file1) */
    char file1_tmp[1024];
    snprintf(file1_tmp, sizeof(file1_tmp), "%s/example.txt.tmp", test_dir);
    f = fopen(file1_tmp, "w");
    assert(f != NULL);
    fputs("new content after atomic save\n", f);
    fclose(f);
    assert(rename(file1_tmp, file1) == 0);

    /* Loads from parent directory table even though inode changed */
    val = 0;
    assert(meta_load(file1, &val));
    assert(val == 0x12345678);

    /* 3. Simulate moving a file to another directory (cross-dir move) */
    char move_file[1024];
    snprintf(move_file, sizeof(move_file), "%s/move_me.txt", test_dir);
    f = fopen(move_file, "w");
    assert(f != NULL);
    fputs("move content\n", f);
    fclose(f);
    assert(meta_save(move_file, 0x87654321) == 0);

    char subdir[512];
    snprintf(subdir, sizeof(subdir), "%s/subdir", test_dir);
    assert(mkdir(subdir, 0755) == 0);

    char file2[1024];
    snprintf(file2, sizeof(file2), "%s/subdir/move_me.txt", test_dir);
    assert(rename(move_file, file2) == 0);

    /* Recovers from file mirror & backfills into subdir */
    val = 0;
    assert(meta_load(file2, &val));
    assert(val == 0x87654321);

    /* Simulate atomic save inside subdir to verify subdir table was backfilled */
    char file2_tmp[1024];
    snprintf(file2_tmp, sizeof(file2_tmp), "%s/subdir/move_me.txt.tmp", test_dir);
    f = fopen(file2_tmp, "w");
    assert(f != NULL);
    fputs("subdir atomic save\n", f);
    fclose(f);
    assert(rename(file2_tmp, file2) == 0);

    val = 0;
    assert(meta_load(file2, &val));
    assert(val == 0x87654321);

    /* 4. Test meta_delete */
    assert(meta_delete(file2) == 0);
    assert(!meta_load(file2, &val));
    assert(meta_delete(file1) == 0);
    assert(!meta_load(file1, &val));

    /* Test LRU eviction (fill 256 entries in a directory) */
    char lru_dir[512];
    snprintf(lru_dir, sizeof(lru_dir), "%s/lru", test_dir);
    assert(mkdir(lru_dir, 0755) == 0);

    for (int i = 0; i < 257; i++) {
        char path[1024];
        snprintf(path, sizeof(path), "%s/f_%03d.txt", lru_dir, i);
        f = fopen(path, "w");
        assert(f != NULL);
        fputs("x", f);
        fclose(f);
        assert(meta_save(path, (uint32_t)(0x1000 + i)) == 0);
    }
    /* Entry 256 must load */
    char f256[1024];
    snprintf(f256, sizeof(f256), "%s/f_256.txt", lru_dir);
    val = 0;
    assert(meta_load(f256, &val));
    assert(val == 0x1100);

    /* Test cwd auto-detection of registered instance */
    char fake_home[] = "/tmp/prgm_cwd_home_XXXXXX";
    char cwd_root[] = "/tmp/prgm_cwd_root_XXXXXX";
    assert(mkdtemp(fake_home) != NULL && mkdtemp(cwd_root) != NULL);
    setenv("HOME", fake_home, 1);
    assert(prgm_instance_register("work", cwd_root) == PRGM_OK);

    char abs_cli[4096];
    assert(realpath(cli_bin, abs_cli) != NULL);
    pid_t pid = fork();
    assert(pid >= 0);
    if (pid == 0) {
        assert(chdir(cwd_root) == 0);
        execl(abs_cli, abs_cli, "--no-plugins", "create", "cwd_proj", (char *)NULL);
        _exit(127);
    }
    int status = 0;
    assert(waitpid(pid, &status, 0) == pid);
    assert(WIFEXITED(status) && WEXITSTATUS(status) == 0);

    char created_proj[1024];
    snprintf(created_proj, sizeof(created_proj), "%s/cwd_proj", cwd_root);
    struct stat st;
    assert(stat(created_proj, &st) == 0 && S_ISDIR(st.st_mode));

    rm_rf(fake_home);
    rm_rf(cwd_root);
    rm_rf(test_dir);
}

#ifndef PRGM_INCLUDE_DIR
#define PRGM_INCLUDE_DIR "include"
#endif
#ifndef PRGM_BUILD_INCLUDE_DIR
#define PRGM_BUILD_INCLUDE_DIR "."
#endif

static void compile_so(const char *c_code, const char *out_so) {
    char src_path[4096];
    snprintf(src_path, sizeof(src_path), "%s.c", out_so);
    FILE *f = fopen(src_path, "w");
    assert(f != NULL);
    fputs(c_code, f);
    fclose(f);

    char cmd[4096 * 2];
    snprintf(cmd, sizeof(cmd), "cc -std=c99 -shared -fPIC -I'%s' -I'%s' -I../include -Iinclude -o '%s' '%s'", PRGM_BUILD_INCLUDE_DIR, PRGM_INCLUDE_DIR, out_so, src_path);
    assert(system(cmd) == 0);
    unlink(src_path);
}

static int g_wrap_order[4];
static int g_wrap_idx = 0;
static int (*g_w1_prev)(prgm_ctx_t *, const char *) = NULL;
static int (*g_w2_prev)(prgm_ctx_t *, const char *) = NULL;

static int w1_create(prgm_ctx_t *c, const char *n) { g_wrap_order[g_wrap_idx++] = 1; return g_w1_prev(c, n); }
static int w2_create(prgm_ctx_t *c, const char *n) { g_wrap_order[g_wrap_idx++] = 2; return g_w2_prev(c, n); }
static int w1_init(prgm_ctx_t *c) { g_w1_prev = prgm_ctx_ops(c)->project_create; prgm_ctx_ops(c)->project_create = w1_create; return PRGM_OK; }
static void w1_fini(prgm_ctx_t *c) { if (prgm_ctx_ops(c)->project_create == w1_create) prgm_ctx_ops(c)->project_create = g_w1_prev; }
static int w2_init(prgm_ctx_t *c) { g_w2_prev = prgm_ctx_ops(c)->project_create; prgm_ctx_ops(c)->project_create = w2_create; return PRGM_OK; }
static void w2_fini(prgm_ctx_t *c) { if (prgm_ctx_ops(c)->project_create == w2_create) prgm_ctx_ops(c)->project_create = g_w2_prev; }

static void test_plugin_v2_system(const char *cli_bin) {
    char tmpdir[] = "/tmp/prgm_test_v2_XXXXXX";
    assert(mkdtemp(tmpdir) != NULL);

    /* 1. Scoped Rollback on init failure */
    char fail_init_so[4096];
    snprintf(fail_init_so, sizeof(fail_init_so), "%s/fail_init.so", tmpdir);
    compile_so("#include \"prgm.h\"\n"
               "static int dummy_cmd(prgm_ctx_t *c, int ac, char **av, void *u) { (void)c;(void)ac;(void)av;(void)u; return 0; }\n"
               "static const prgm_cmd_t cmds[] = { { .name = \"leaked_cmd\", .handler = dummy_cmd } };\n"
               "static int fail_init_fn(prgm_ctx_t *c) { (void)c; return PRGM_ERR_IO; }\n"
               "PRGM_PLUGIN_EXPORT({\n"
               "    PRGM_PLUGIN_HEADER,\n"
               "    .name = \"fail_init\",\n"
               "    .commands = cmds,\n"
               "    .command_count = 1,\n"
               "    .init = fail_init_fn\n"
               "});\n", fail_init_so);

    prgm_ctx_t *ctx = prgm_ctx_new();
    assert(ctx != NULL);
    assert(prgm_plugin_load(ctx, fail_init_so, PRGM_LOAD_STRICT) == PRGM_ERR_IO);
    assert(prgm_cmd_find(ctx, "leaked_cmd") == NULL);
    prgm_ctx_free(ctx);

    /* 2. Unload & Rollback */
    char plug_a_so[4096];
    snprintf(plug_a_so, sizeof(plug_a_so), "%s/plug_a.so", tmpdir);
    compile_so("#include \"prgm.h\"\n"
               "static int a_cmd(prgm_ctx_t *c, int ac, char **av, void *u) { (void)c;(void)ac;(void)av;(void)u; return 0; }\n"
               "static const prgm_cmd_t cmds[] = { { .name = \"a_cmd\", .handler = a_cmd } };\n"
               "PRGM_PLUGIN_EXPORT({\n"
               "    PRGM_PLUGIN_HEADER,\n"
               "    .name = \"plug_a\",\n"
               "    .version = \"1.0.0\",\n"
               "    .commands = cmds,\n"
               "    .command_count = 1\n"
               "});\n", plug_a_so);

    ctx = prgm_ctx_new();
    assert(ctx != NULL);
    assert(prgm_plugin_load(ctx, plug_a_so, PRGM_LOAD_STRICT) == PRGM_OK);
    assert(prgm_cmd_find(ctx, "a_cmd") != NULL);
    assert(prgm_plugin_unload(ctx, "plug_a") == PRGM_OK);
    assert(prgm_cmd_find(ctx, "a_cmd") == NULL);
    prgm_ctx_free(ctx);

    /* 3. Precedence */
    char high_dir[512], low_dir[512];
    snprintf(high_dir, sizeof(high_dir), "%s/high", tmpdir);
    snprintf(low_dir, sizeof(low_dir), "%s/low", tmpdir);
    assert(mkdir(high_dir, 0755) == 0);
    assert(mkdir(low_dir, 0755) == 0);

    char high_so[8192], low_so[8192];
    snprintf(high_so, sizeof(high_so), "%s/override.so", high_dir);
    snprintf(low_so, sizeof(low_so), "%s/override.so", low_dir);

    compile_so("#include \"prgm.h\"\n"
               "PRGM_PLUGIN_EXPORT({ PRGM_PLUGIN_HEADER, .name = \"shadow_test\", .version = \"2.0.0\", .summary = \"high\" });\n", high_so);

    compile_so("#include \"prgm.h\"\n"
               "PRGM_PLUGIN_EXPORT({ PRGM_PLUGIN_HEADER, .name = \"shadow_test\", .version = \"1.0.0\", .summary = \"low\" });\n", low_so);

    const char *dirs[] = { high_dir, low_dir };
    ctx = prgm_ctx_new();
    assert(ctx != NULL);
    assert(prgm_plugin_load_dirs(ctx, dirs, 2, PRGM_LOAD_DEFAULT) == PRGM_OK);
    const prgm_plugin_desc_t *win = prgm_plugin_find(ctx, "shadow_test");
    assert(win != NULL);
    assert(strcmp(win->version, "2.0.0") == 0);
    prgm_ctx_free(ctx);

    /* 4. VTable Chaining & LIFO Unwind */
    char chain_root[] = "/tmp/prgm_chain_root_XXXXXX";
    assert(mkdtemp(chain_root) != NULL);
    ctx = prgm_ctx_open(chain_root);
    assert(ctx != NULL);
    const prgm_plugin_desc_t p1 = { PRGM_PLUGIN_HEADER, .name = "w1", .init = w1_init, .fini = w1_fini };
    const prgm_plugin_desc_t p2 = { PRGM_PLUGIN_HEADER, .name = "w2", .init = w2_init, .fini = w2_fini };
    assert(prgm_plugin_register(ctx, &p1) == PRGM_OK);
    assert(prgm_plugin_register(ctx, &p2) == PRGM_OK);

    g_wrap_idx = 0;
    assert(prgm_project_create(ctx, "chained") == PRGM_OK);
    assert(g_wrap_idx == 2 && g_wrap_order[0] == 2 && g_wrap_order[1] == 1);
    prgm_ctx_free(ctx);
    rm_rf(chain_root);

    /* 8. CLI Integration */
    pid_t pid = fork();
    assert(pid >= 0);
    if (pid == 0) {
        freopen("/dev/null", "w", stdout);
        execl(cli_bin, cli_bin, "--no-plugins", "-m", high_so, "plugin", "list", (char *)NULL);
        _exit(127);
    }
    int status = 0;
    assert(waitpid(pid, &status, 0) == pid);
    assert(WIFEXITED(status) && WEXITSTATUS(status) == 0);

    pid = fork();
    assert(pid >= 0);
    if (pid == 0) {
        freopen("/dev/null", "w", stdout);
        execl(cli_bin, cli_bin, "--no-plugins", "-m", high_so, "plugin", "info", "shadow_test", (char *)NULL);
        _exit(127);
    }
    assert(waitpid(pid, &status, 0) == pid);
    assert(WIFEXITED(status) && WEXITSTATUS(status) == 0);

    rm_rf(tmpdir);
}

static int run_cli_capture(const char *cli_bin, char *const argv[], char *out, size_t out_sz, int capture_stderr) {
    int pfd[2];
    assert(pipe(pfd) == 0);
    pid_t pid = fork();
    assert(pid >= 0);
    if (pid == 0) {
        close(pfd[0]);
        dup2(pfd[1], capture_stderr ? STDERR_FILENO : STDOUT_FILENO);
        freopen("/dev/null", "w", capture_stderr ? stdout : stderr);
        close(pfd[1]);
        execv(cli_bin, argv);
        _exit(127);
    }
    close(pfd[1]);
    size_t pos = 0;
    ssize_t r;
    while (pos + 1 < out_sz && (r = read(pfd[0], out + pos, out_sz - 1 - pos)) > 0)
        pos += (size_t)r;
    out[pos] = '\0';
    close(pfd[0]);
    int status = 0;
    assert(waitpid(pid, &status, 0) == pid);
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

static void test_help_and_autocorrect(const char *cli_bin, const char *sample_so) {
    char buf[4096];

    char *help_create[] = { (char *)cli_bin, "--no-plugins", "help", "create", NULL };
    assert(run_cli_capture(cli_bin, help_create, buf, sizeof(buf), 0) == 0);
    assert(strstr(buf, "usage: prgm create <name>") != NULL);
    assert(strstr(buf, "Create a new project directory within the resolved workspace root.") != NULL);

    char *inst_help[] = { (char *)cli_bin, "--no-plugins", "instance", "--help", NULL };
    assert(run_cli_capture(cli_bin, inst_help, buf, sizeof(buf), 0) == 0);
    assert(strstr(buf, "subcommands:") != NULL);
    assert(strstr(buf, "add <name> <path>") != NULL);

    char abs_sample[4096];
    assert(realpath(sample_so, abs_sample) != NULL);
    char *mod_help[] = { (char *)cli_bin, "--no-plugins", "-m", abs_sample, "hello", "-h", NULL };
    assert(run_cli_capture(cli_bin, mod_help, buf, sizeof(buf), 0) == 0);
    assert(strstr(buf, "usage: prgm hello [args...]") != NULL);
    assert(strstr(buf, "sample module command") != NULL);

    char *typo_cmd[] = { (char *)cli_bin, "--no-plugins", "crate", NULL };
    assert(run_cli_capture(cli_bin, typo_cmd, buf, sizeof(buf), 1) != 0);
    assert(strstr(buf, "did you mean 'create'?") != NULL);

    char *typo_transp[] = { (char *)cli_bin, "--no-plugins", "lsit", NULL };
    assert(run_cli_capture(cli_bin, typo_transp, buf, sizeof(buf), 1) != 0);
    assert(strstr(buf, "did you mean 'list'?") != NULL);

    char *typo_short[] = { (char *)cli_bin, "--no-plugins", "mr", NULL };
    assert(run_cli_capture(cli_bin, typo_short, buf, sizeof(buf), 1) != 0);
    assert(strstr(buf, "did you mean 'rm'?") != NULL);

    char *typo_help[] = { (char *)cli_bin, "--no-plugins", "help", "hlep", NULL };
    assert(run_cli_capture(cli_bin, typo_help, buf, sizeof(buf), 1) != 0);
    assert(strstr(buf, "did you mean 'help'?") != NULL);

    char *typo_sub[] = { (char *)cli_bin, "--no-plugins", "instance", "ad", NULL };
    assert(run_cli_capture(cli_bin, typo_sub, buf, sizeof(buf), 1) != 0);
    assert(strstr(buf, "did you mean 'add'?") != NULL);

    char *typo_opt[] = { (char *)cli_bin, "--no-plugins", "--hlp", NULL };
    assert(run_cli_capture(cli_bin, typo_opt, buf, sizeof(buf), 1) != 0);
    assert(strstr(buf, "did you mean '--help'?") != NULL);

    char *no_match[] = { (char *)cli_bin, "--no-plugins", "zzzzzzzz", NULL };
    assert(run_cli_capture(cli_bin, no_match, buf, sizeof(buf), 1) != 0);
    assert(strstr(buf, "did you mean") == NULL);
}

int main(int argc, char **argv) {
    assert(argc >= 4);
    test_crud();
    test_instance_management();
    test_vtable();
    test_commands();
    test_modules(argv[1], argv[2], argv[3]);
    test_dropin_plugin_folder(argv[1], argv[3]);
    test_meta(argv[3]);
    test_plugin_v2_system(argv[3]);
    test_help_and_autocorrect(argv[3], argv[1]);
    if (argc >= 5)
        test_archive_module(argv[4]);
    return 0;
}
