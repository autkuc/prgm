#define _XOPEN_SOURCE 700
#include "prgm.h"
#include "archive.h"
#include <archive.h>
#include <archive_entry.h>
#include <dirent.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

#define PRGM_MAX_PACK_DEPTH 256

static void setup_write_format(struct archive *a, const char *path) {
    if (archive_write_set_format_filter_by_ext(a, path) != ARCHIVE_OK)
        archive_write_set_format_pax_restricted(a);
}

static int pack_tree(struct archive *a, const char *base_dir, const char *rel_dir,
                     char *buf, size_t buf_sz, int depth) {
    if (depth > PRGM_MAX_PACK_DEPTH)
        return PRGM_ERR_IO;

    char current_dir[PATH_MAX];
    int n = (rel_dir && *rel_dir)
        ? snprintf(current_dir, sizeof(current_dir), "%s/%s", base_dir, rel_dir)
        : snprintf(current_dir, sizeof(current_dir), "%s", base_dir);
    if (n < 0 || (size_t)n >= sizeof(current_dir))
        return PRGM_ERR_NOMEM;

    DIR *d = opendir(current_dir);
    if (!d)
        return PRGM_ERR_IO;

    int err = PRGM_OK;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0)
            continue;

        char sub_rel[PATH_MAX];
        n = (rel_dir && *rel_dir)
            ? snprintf(sub_rel, sizeof(sub_rel), "%s/%s", rel_dir, ent->d_name)
            : snprintf(sub_rel, sizeof(sub_rel), "%s", ent->d_name);
        if (n < 0 || (size_t)n >= sizeof(sub_rel)) {
            err = PRGM_ERR_NOMEM;
            break;
        }

        char full_path[PATH_MAX];
        n = snprintf(full_path, sizeof(full_path), "%s/%s", base_dir, sub_rel);
        if (n < 0 || (size_t)n >= sizeof(full_path)) {
            err = PRGM_ERR_NOMEM;
            break;
        }

        struct stat st;
        if (lstat(full_path, &st) != 0)
            continue;

        int fd = -1;
        if (S_ISREG(st.st_mode)) {
            fd = open(full_path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
            if (fd < 0) {
                err = PRGM_ERR_IO;
                break;
            }
            struct stat fst;
            if (fstat(fd, &fst) != 0 || !S_ISREG(fst.st_mode)) {
                close(fd);
                err = PRGM_ERR_IO;
                break;
            }
            st = fst;
        }

        struct archive_entry *entry = archive_entry_new();
        if (!entry) {
            if (fd >= 0) close(fd);
            err = PRGM_ERR_NOMEM;
            break;
        }

        archive_entry_set_pathname(entry, sub_rel);
        archive_entry_copy_stat(entry, &st);

        if (S_ISLNK(st.st_mode)) {
            char target[PATH_MAX];
            ssize_t r = readlink(full_path, target, sizeof(target) - 1);
            if (r < 0 || (size_t)r >= sizeof(target) - 1) {
                archive_entry_free(entry);
                err = PRGM_ERR_IO;
                break;
            }
            target[r] = '\0';
            archive_entry_set_symlink(entry, target);
        }

        if (archive_write_header(a, entry) != ARCHIVE_OK) {
            archive_entry_free(entry);
            if (fd >= 0) close(fd);
            err = PRGM_ERR_ARCHIVE;
            break;
        }

        if (fd >= 0) {
            ssize_t bytes;
            while ((bytes = read(fd, buf, buf_sz)) > 0) {
                if (archive_write_data(a, buf, (size_t)bytes) < 0) {
                    err = PRGM_ERR_ARCHIVE;
                    break;
                }
            }
            if (bytes < 0 && err == PRGM_OK)
                err = PRGM_ERR_IO;
            close(fd);
        }

        archive_entry_free(entry);
        if (err != PRGM_OK)
            break;

        if (S_ISDIR(st.st_mode)) {
            err = pack_tree(a, base_dir, sub_rel, buf, buf_sz, depth + 1);
            if (err != PRGM_OK)
                break;
        }
    }

    closedir(d);
    return err;
}

static int pack_project(prgm_ctx_t *ctx, const char *name, const char *archive_path) {
    if (!ctx || !name || !archive_path || !*archive_path)
        return PRGM_ERR_INVALID;

    char project_path[PATH_MAX];
    int err = prgm_project_resolve(ctx, name, project_path, sizeof(project_path));
    if (err != PRGM_OK)
        return err;

    struct stat st;
    if (stat(project_path, &st) != 0 || !S_ISDIR(st.st_mode))
        return PRGM_ERR_NOT_FOUND;

    struct archive *a = archive_write_new();
    if (!a)
        return PRGM_ERR_NOMEM;

    setup_write_format(a, archive_path);

    if (archive_write_open_filename(a, archive_path) != ARCHIVE_OK) {
        archive_write_free(a);
        return PRGM_ERR_IO;
    }

    char *io_buf = malloc(16384);
    if (!io_buf) {
        archive_write_close(a);
        archive_write_free(a);
        return PRGM_ERR_NOMEM;
    }

    err = pack_tree(a, project_path, "", io_buf, 16384, 0);
    free(io_buf);

    if (archive_write_close(a) != ARCHIVE_OK && err == PRGM_OK)
        err = PRGM_ERR_ARCHIVE;
    archive_write_free(a);

    return err;
}

static int extract_default_name(const char *archive_path, char *out_name, size_t max_len) {
    const char *base = strrchr(archive_path, '/');
    base = base ? base + 1 : archive_path;

    int n = snprintf(out_name, max_len, "%s", base);
    if (n < 0 || (size_t)n >= max_len)
        return PRGM_ERR_NOMEM;

    static const char *const exts[] = {
        ".tar.gz", ".tar.xz", ".tar.bz2", ".tar.zst", ".tgz", ".tar", ".zip"
    };
    size_t nlen = strlen(out_name);
    for (size_t i = 0; i < sizeof(exts) / sizeof(exts[0]); i++) {
        size_t elen = strlen(exts[i]);
        if (nlen > elen && strcmp(out_name + nlen - elen, exts[i]) == 0) {
            out_name[nlen - elen] = '\0';
            break;
        }
    }
    return PRGM_OK;
}

static int unpack_project(prgm_ctx_t *ctx, const char *archive_path, const char *target_name) {
    if (!ctx || !archive_path || !*archive_path)
        return PRGM_ERR_INVALID;

    char proj_name[PATH_MAX];
    int err;
    if (target_name && *target_name) {
        int n = snprintf(proj_name, sizeof(proj_name), "%s", target_name);
        if (n < 0 || (size_t)n >= sizeof(proj_name))
            return PRGM_ERR_NOMEM;
    } else if ((err = extract_default_name(archive_path, proj_name, sizeof(proj_name))) != PRGM_OK) {
        return err;
    }

    struct archive *a = archive_read_new();
    struct archive *ext = archive_write_disk_new();
    if (!a || !ext) {
        if (a) archive_read_free(a);
        if (ext) archive_write_free(ext);
        return PRGM_ERR_NOMEM;
    }

    archive_read_support_format_all(a);
    archive_read_support_filter_all(a);
    archive_write_disk_set_options(ext,
        ARCHIVE_EXTRACT_TIME | ARCHIVE_EXTRACT_PERM |
        ARCHIVE_EXTRACT_SECURE_NODOTDOT | ARCHIVE_EXTRACT_SECURE_SYMLINKS);

    if (archive_read_open_filename(a, archive_path, 16384) != ARCHIVE_OK) {
        archive_read_free(a);
        archive_write_free(ext);
        return PRGM_ERR_IO;
    }

    int created = 0;
    char target_dir[PATH_MAX];

    if ((err = prgm_project_create(ctx, proj_name)) != PRGM_OK)
        goto cleanup;
    created = 1;

    if ((err = prgm_project_resolve(ctx, proj_name, target_dir, sizeof(target_dir))) != PRGM_OK)
        goto cleanup;

    struct archive_entry *entry;
    int r;
    while ((r = archive_read_next_header(a, &entry)) == ARCHIVE_OK) {
        const char *entry_path = archive_entry_pathname(entry);
        if (!entry_path || archive_entry_hardlink(entry) != NULL) {
            err = PRGM_ERR_ARCHIVE;
            break;
        }
        mode_t ftype = archive_entry_filetype(entry);
        if (ftype != AE_IFREG && ftype != AE_IFDIR && ftype != AE_IFLNK) {
            err = PRGM_ERR_ARCHIVE;
            break;
        }
        archive_entry_set_mode(entry, archive_entry_mode(entry) & ~(mode_t)06000);

        /* Strip leading '/' and './' prefixes while preserving dotfiles like '.gitignore'. */
        while (*entry_path == '/' || (entry_path[0] == '.' && entry_path[1] == '/'))
            entry_path += (*entry_path == '/') ? 1 : 2;

        if (!*entry_path || strcmp(entry_path, ".") == 0)
            continue;

        char full_entry_path[PATH_MAX];
        int n = snprintf(full_entry_path, sizeof(full_entry_path), "%s/%s", target_dir, entry_path);
        if (n < 0 || (size_t)n >= sizeof(full_entry_path)) {
            err = PRGM_ERR_NOMEM;
            break;
        }
        archive_entry_set_pathname(entry, full_entry_path);

        if (archive_write_header(ext, entry) != ARCHIVE_OK) {
            err = PRGM_ERR_ARCHIVE;
            break;
        }

        const void *buff;
        size_t size;
        int64_t offset;
        int dr;
        while ((dr = archive_read_data_block(a, &buff, &size, &offset)) == ARCHIVE_OK) {
            if (archive_write_data_block(ext, buff, size, offset) != ARCHIVE_OK) {
                err = PRGM_ERR_ARCHIVE;
                break;
            }
        }
        if (err != PRGM_OK)
            break;
        if (dr != ARCHIVE_EOF || archive_write_finish_entry(ext) != ARCHIVE_OK) {
            err = PRGM_ERR_ARCHIVE;
            break;
        }
    }

    if (err == PRGM_OK && r != ARCHIVE_EOF)
        err = PRGM_ERR_ARCHIVE;

cleanup:
    archive_read_close(a);
    archive_read_free(a);
    archive_write_close(ext);
    archive_write_free(ext);

    if (err != PRGM_OK) {
        if (created)
            prgm_project_remove(ctx, proj_name);
        return err;
    }

    return PRGM_OK;
}

static int cmd_pack(prgm_ctx_t *ctx, int c, char **v, void *ud) {
    (void)ud;
    return c == 2 ? pack_project(ctx, v[0], v[1]) : PRGM_ERR_INVALID;
}

static int cmd_unpack(prgm_ctx_t *ctx, int c, char **v, void *ud) {
    (void)ud;
    return (c >= 1 && c <= 2) ? unpack_project(ctx, v[0], c > 1 ? v[1] : NULL) : PRGM_ERR_INVALID;
}

static const prgm_cmd_t archive_cmds[] = {
    {
        "pack", "pack <name> <file>", "archive a project", cmd_pack, NULL, PRGM_CMD_NONE,
        "Pack project <name> into archive <file>."
    },
    {
        "unpack", "unpack <file> [name]", "extract project archive", cmd_unpack, NULL, PRGM_CMD_NONE,
        "Extract archive <file> into a new project (defaults to archive basename)."
    },
};

PRGM_PLUGIN_EXPORT({
    PRGM_PLUGIN_HEADER,
    .name          = "archive",
    .version       = "0.1.0",
    .summary       = "Pack and unpack project archives via libarchive",
    .author        = "Ali Utku Çakır",
    .license       = "Apache 2.0",
    .commands      = archive_cmds,
    .command_count = PRGM_PLUGIN_ARRAY_LEN(archive_cmds),
});
