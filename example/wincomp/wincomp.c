#define _POSIX_C_SOURCE 200809L
#include "prgm.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#else
#include <strings.h>
#endif

static int (*prev_validate)(const char *);
static int (*prev_create)(prgm_ctx_t *, const char *);
#ifdef _WIN32
static int (*prev_mkdir_p)(const char *);
static int (*prev_rmtree)(const char *);
static int (*prev_roots_get)(char *, size_t, size_t *);
static int (*prev_roots_put)(const char *, size_t);
#endif

/* --- Name Validation & Case-Insensitive Create --- */

static int is_dos_reserved(const char *name) {
    static const char *const res[] = {
        "CON", "PRN", "AUX", "NUL",
        "COM1", "COM2", "COM3", "COM4", "COM5", "COM6", "COM7", "COM8", "COM9",
        "LPT1", "LPT2", "LPT3", "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9"
    };
    char up[16];
    size_t i = 0;
    while (name[i] && name[i] != '.' && i < sizeof(up) - 1) {
        up[i] = (char)toupper((unsigned char)name[i]);
        i++;
    }
    up[i] = '\0';
    for (size_t k = 0; k < sizeof(res) / sizeof(res[0]); k++) {
        if (strcmp(up, res[k]) == 0) return 1;
    }
    return 0;
}

static int win_validate_name(const char *name) {
    int rc = prev_validate ? prev_validate(name) : PRGM_OK;
    if (rc != PRGM_OK) return rc;
    size_t len = strlen(name);
    if (name[len - 1] == '.' || name[len - 1] == ' ') return PRGM_ERR_INVALID;
    if (strpbrk(name, "<>:\"|?*") != NULL || is_dos_reserved(name)) return PRGM_ERR_INVALID;
    return PRGM_OK;
}

static int win_project_create(prgm_ctx_t *ctx, const char *name) {
    if (!ctx || !name) return PRGM_ERR_INVALID;
    if (win_validate_name(name) != PRGM_OK) return PRGM_ERR_INVALID;

    char **names = NULL;
    size_t count = 0;
    if (prgm_project_list(ctx, &names, &count) == PRGM_OK) {
        int dup = 0;
        for (size_t i = 0; i < count; i++) {
#ifdef _WIN32
            if (_stricmp(names[i], name) == 0) { dup = 1; break; }
#else
            if (strcasecmp(names[i], name) == 0) { dup = 1; break; }
#endif
        }
        prgm_project_list_free(names, count);
        if (dup) return PRGM_ERR_EXISTS;
    }
    return prev_create ? prev_create(ctx, name) : PRGM_ERR_INVALID;
}

/* --- Win32 Native Backends (UTF-16 Long Paths & Registry) --- */

#ifdef _WIN32
static wchar_t *utf8_to_wide_long(const char *path) {
    int wlen = MultiByteToWideChar(CP_UTF8, 0, path, -1, NULL, 0);
    if (wlen <= 0) return NULL;
    int add_prefix = (path[0] && path[1] == ':' && strncmp(path, "\\\\?\\", 4) != 0);
    wchar_t *buf = malloc(((size_t)wlen + (add_prefix ? 4 : 0)) * sizeof(wchar_t));
    if (!buf) return NULL;
    wchar_t *dst = buf;
    if (add_prefix) { memcpy(dst, L"\\\\?\\", 4 * sizeof(wchar_t)); dst += 4; }
    MultiByteToWideChar(CP_UTF8, 0, path, -1, dst, wlen);
    for (wchar_t *p = dst; *p; p++) if (*p == L'/') *p = L'\\';
    return buf;
}

static int win_rmtree_w(const wchar_t *dir) {
    size_t dlen = wcslen(dir);
    wchar_t *pat = malloc((dlen + 3) * sizeof(wchar_t));
    if (!pat) return PRGM_ERR_NOMEM;
    swprintf(pat, dlen + 3, L"%ls\\*", dir);

    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    free(pat);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
            size_t clen = dlen + 1 + wcslen(fd.cFileName) + 1;
            wchar_t *child = malloc(clen * sizeof(wchar_t));
            if (!child) { FindClose(h); return PRGM_ERR_NOMEM; }
            swprintf(child, clen, L"%ls\\%ls", dir, fd.cFileName);
            SetFileAttributesW(child, FILE_ATTRIBUTE_NORMAL);
            int rc = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                ? win_rmtree_w(child)
                : (DeleteFileW(child) ? PRGM_OK : PRGM_ERR_IO);
            free(child);
            if (rc != PRGM_OK) { FindClose(h); return rc; }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    SetFileAttributesW(dir, FILE_ATTRIBUTE_NORMAL);
    return RemoveDirectoryW(dir) ? PRGM_OK : PRGM_ERR_IO;
}

static int win_rmtree(const char *path) {
    wchar_t *w = utf8_to_wide_long(path);
    if (!w) return PRGM_ERR_NOMEM;
    int rc = win_rmtree_w(w);
    free(w);
    return rc;
}

static int win_mkdir_p(const char *path) {
    wchar_t *w = utf8_to_wide_long(path);
    if (!w) return PRGM_ERR_NOMEM;
    for (wchar_t *p = w + 7; *p; p++) {
        if (*p == L'\\') {
            *p = L'\0';
            CreateDirectoryW(w, NULL);
            *p = L'\\';
        }
    }
    int ok = CreateDirectoryW(w, NULL) || GetLastError() == ERROR_ALREADY_EXISTS;
    free(w);
    return ok ? PRGM_OK : PRGM_ERR_IO;
}

#define WINCOMP_REG_KEY "Software\\prgm\\Instances"

static int win_roots_get(char *buf, size_t max_len, size_t *out_len) {
    HKEY hk;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, WINCOMP_REG_KEY, 0, KEY_READ, &hk) != ERROR_SUCCESS)
        return PRGM_ERR_NOT_FOUND;
    size_t pos = 0;
    char name[256], val[4096];
    DWORD idx = 0, nlen, vlen, type;
    for (;; idx++) {
        nlen = sizeof(name); vlen = sizeof(val);
        if (RegEnumValueA(hk, idx, name, &nlen, NULL, &type, (LPBYTE)val, &vlen) != ERROR_SUCCESS)
            break;
        if (type != REG_SZ) continue;
        int n = snprintf(buf + pos, max_len - pos, "%s=%s\n", name, val);
        if (n < 0 || (size_t)n >= max_len - pos) { RegCloseKey(hk); return PRGM_ERR_NOMEM; }
        pos += (size_t)n;
    }
    RegCloseKey(hk);
    buf[pos] = '\0';
    if (out_len) *out_len = pos;
    return PRGM_OK;
}

static int win_roots_put(const char *buf, size_t len) {
    RegDeleteKeyA(HKEY_CURRENT_USER, WINCOMP_REG_KEY);
    if (len == 0) return PRGM_OK;
    HKEY hk;
    if (RegCreateKeyExA(HKEY_CURRENT_USER, WINCOMP_REG_KEY, 0, NULL, 0,
                        KEY_WRITE, NULL, &hk, NULL) != ERROR_SUCCESS)
        return PRGM_ERR_IO;
    char *copy = malloc(len + 1);
    if (!copy) { RegCloseKey(hk); return PRGM_ERR_NOMEM; }
    memcpy(copy, buf, len); copy[len] = '\0';
    char *ctx = NULL;
    for (char *line = strtok_s(copy, "\n", &ctx); line; line = strtok_s(NULL, "\n", &ctx)) {
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        RegSetValueExA(hk, line, 0, REG_SZ, (const BYTE *)(eq + 1), (DWORD)strlen(eq + 1) + 1);
    }
    free(copy);
    RegCloseKey(hk);
    return PRGM_OK;
}
#endif

/* --- CLI Commands --- */

static int cmd_winpath(prgm_ctx_t *ctx, int argc, char **argv, void *ud) {
    (void)ud;
    if (argc != 1) return PRGM_ERR_INVALID;
    char path[4096];
    int err = prgm_project_resolve(ctx, argv[0], path, sizeof(path));
    if (err != PRGM_OK) return err;
    for (char *p = path; *p; p++) if (*p == '/') *p = '\\';
    if (strlen(path) >= 260 && path[0] && path[1] == ':')
        printf("\\\\?\\%s\n", path);
    else
        puts(path);
    return PRGM_OK;
}

static int cmd_open(prgm_ctx_t *ctx, int argc, char **argv, void *ud) {
    (void)ud;
    if (argc != 1) return PRGM_ERR_INVALID;
    char path[4096];
    int err = prgm_project_resolve(ctx, argv[0], path, sizeof(path));
    if (err != PRGM_OK) return err;
#ifdef _WIN32
    for (char *p = path; *p; p++) if (*p == '/') *p = '\\';
    return ((INT_PTR)ShellExecuteA(NULL, "explore", path, NULL, NULL, SW_SHOWNORMAL) > 32)
        ? PRGM_OK : PRGM_ERR_IO;
#else
    (void)path;
    return PRGM_ERR_IO;
#endif
}

/* --- Lifecycle & Export --- */

static int wincomp_init(prgm_ctx_t *ctx) {
    prgm_ops_t *ops = prgm_ctx_ops(ctx);
    prev_validate = ops->validate_name;
    prev_create   = ops->project_create;
    ops->validate_name  = win_validate_name;
    ops->project_create = win_project_create;
#ifdef _WIN32
    prev_mkdir_p   = ops->mkdir_p;
    prev_rmtree    = ops->rmtree;
    prev_roots_get = ops->roots_get;
    prev_roots_put = ops->roots_put;
    ops->mkdir_p   = win_mkdir_p;
    ops->rmtree    = win_rmtree;
    ops->roots_get = win_roots_get;
    ops->roots_put = win_roots_put;
#endif
    return PRGM_OK;
}

static void wincomp_fini(prgm_ctx_t *ctx) {
    prgm_ops_t *ops = prgm_ctx_ops(ctx);
    if (!ops) return;
    if (ops->validate_name  == win_validate_name)  ops->validate_name  = prev_validate;
    if (ops->project_create == win_project_create) ops->project_create = prev_create;
#ifdef _WIN32
    if (ops->mkdir_p   == win_mkdir_p)   ops->mkdir_p   = prev_mkdir_p;
    if (ops->rmtree    == win_rmtree)    ops->rmtree    = prev_rmtree;
    if (ops->roots_get == win_roots_get) ops->roots_get = prev_roots_get;
    if (ops->roots_put == win_roots_put) ops->roots_put = prev_roots_put;
#endif
}

static const prgm_cmd_t wincomp_cmds[] = {
    {
        "winpath", "winpath <name>", "print Windows backslash project path", cmd_winpath, NULL, PRGM_CMD_NONE,
        "Resolve project <name> and print its Windows backslash path."
    },
    {
        "open", "open <name>", "open project in Windows Explorer", cmd_open, NULL, PRGM_CMD_NONE,
        "Open project <name> in Windows Explorer."
    },
};

PRGM_PLUGIN_EXPORT({
    PRGM_PLUGIN_HEADER,
    .name          = "wincomp",
    .version       = "0.1.0",
    .summary       = "Windows filename safety, path helpers, and Win32 platform backend",
    .author        = "Ali Utku Çakır",
    .license       = "Apache 2.0",
    .commands      = wincomp_cmds,
    .command_count = PRGM_PLUGIN_ARRAY_LEN(wincomp_cmds),
    .init          = wincomp_init,
    .fini          = wincomp_fini,
});