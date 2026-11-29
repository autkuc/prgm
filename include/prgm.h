#ifndef PRGM_H
#define PRGM_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PRGM_ABI_VERSION   3u
#define PRGM_VERSION_MAJOR 0
#define PRGM_VERSION_MINOR 1
#define PRGM_VERSION_PATCH 0
#define PRGM_PLUGIN_SYMBOL "prgm_plugin"

#if defined(__APPLE__)
#  define PRGM_PLUGIN_EXT ".dylib"
#elif defined(_WIN32)
#  define PRGM_PLUGIN_EXT ".dll"
#else
#  define PRGM_PLUGIN_EXT ".so"
#endif

#if defined(_WIN32) || defined(__CYGWIN__)
#  ifdef PRGM_BUILDING
#    define PRGM_API __declspec(dllexport)
#  else
#    define PRGM_API __declspec(dllimport)
#  endif
#elif defined(__GNUC__) && __GNUC__ >= 4
#  define PRGM_API __attribute__((visibility("default")))
#else
#  define PRGM_API
#endif

enum prgm_err {
    PRGM_OK            =  0,
    PRGM_ERR_EXISTS    = -1,
    PRGM_ERR_NOT_FOUND = -2,
    PRGM_ERR_INVALID   = -3,
    PRGM_ERR_IO        = -4,
    PRGM_ERR_ARCHIVE   = -5,
    PRGM_ERR_NOMEM     = -6,
    PRGM_ERR_MODULE    = -7,
    PRGM_ERR_ABI       = -8,
    PRGM_ERR_ABORTED   = -9
};

typedef struct prgm_ctx prgm_ctx_t;

typedef struct {
    char *name;
    char *root;
} prgm_instance_t;


typedef struct {
    int (*project_create)(prgm_ctx_t *ctx, const char *name);
    int (*project_remove)(prgm_ctx_t *ctx, const char *name);
    int (*project_resolve)(prgm_ctx_t *ctx, const char *name, char *out_path, size_t max_len);
    int (*project_exists)(prgm_ctx_t *ctx, const char *name);
    int (*project_list)(prgm_ctx_t *ctx, char ***out_names, size_t *out_count);

    int (*roots_get)(char *buf, size_t max_len, size_t *out_len);
    int (*roots_put)(const char *buf, size_t len);

    int (*validate_name)(const char *name);
    int (*mkdir_p)(const char *path);
    int (*rmtree)(const char *path);
} prgm_ops_t;


#define PRGM_CMD_NONE   0u
#define PRGM_CMD_NO_CTX (1u << 0)

typedef int (*prgm_cmd_fn)(prgm_ctx_t *ctx, int argc, char **argv, void *userdata);

typedef struct {
    const char *name;
    const char *usage;
    const char *summary;
    prgm_cmd_fn handler;
    void *userdata;
    unsigned int flags;
    const char *description;
} prgm_cmd_t;


typedef struct {
    unsigned int abi_version;
    const char *name;
    const char *version;
    const char *summary;
    const char *author;
    const char *license;
    const prgm_cmd_t *commands;
    size_t command_count;
    int  (*init)(prgm_ctx_t *ctx);
    void (*fini)(prgm_ctx_t *ctx);
} prgm_plugin_desc_t;

#define PRGM_PLUGIN_ARRAY_LEN(arr) (sizeof(arr) / sizeof((arr)[0]))
#define PRGM_PLUGIN_HEADER         .abi_version = PRGM_ABI_VERSION
#define PRGM_PLUGIN_EXPORT(...)    PRGM_API const prgm_plugin_desc_t prgm_plugin = __VA_ARGS__

#define PRGM_LOAD_DEFAULT 0u
#define PRGM_LOAD_STRICT  (1u << 0)

#include "meta.h"

/* Version & errors */
PRGM_API unsigned int prgm_abi_version(void);
PRGM_API const char *prgm_strerror(int errcode);
PRGM_API const char *prgm_ctx_last_error(const prgm_ctx_t *ctx);

/* Context lifecycle */
PRGM_API prgm_ctx_t *prgm_ctx_new(void);
PRGM_API prgm_ctx_t *prgm_ctx_open(const char *root_dir);
PRGM_API prgm_ctx_t *prgm_ctx_open_instance(const char *instance_name);
PRGM_API int prgm_ctx_set_root(prgm_ctx_t *ctx, const char *root_dir);
PRGM_API int prgm_ctx_set_instance(prgm_ctx_t *ctx, const char *instance_name);
PRGM_API const char *prgm_ctx_root(const prgm_ctx_t *ctx);
PRGM_API void prgm_ctx_free(prgm_ctx_t *ctx);

/* Instance registry */
PRGM_API int prgm_instance_register(const char *name, const char *root_dir);
PRGM_API int prgm_instance_unregister(const char *name);
PRGM_API int prgm_instance_list(prgm_instance_t **out_items, size_t *out_count);
PRGM_API void prgm_instance_list_free(prgm_instance_t *items, size_t count);

/* Projects */
PRGM_API int prgm_project_create(prgm_ctx_t *ctx, const char *name);
PRGM_API int prgm_project_exists(prgm_ctx_t *ctx, const char *name);
PRGM_API int prgm_project_resolve(prgm_ctx_t *ctx, const char *name, char *out_path, size_t max_len);
PRGM_API int prgm_project_remove(prgm_ctx_t *ctx, const char *name);
PRGM_API int prgm_project_list(prgm_ctx_t *ctx, char ***out_names, size_t *out_count);
PRGM_API void prgm_project_list_free(char **names, size_t count);

/* Ops VTable & Commands */
PRGM_API prgm_ops_t *prgm_ctx_ops(prgm_ctx_t *ctx);
PRGM_API const prgm_ops_t *prgm_ops_defaults(void);
PRGM_API const prgm_cmd_t *prgm_cmd_find(const prgm_ctx_t *ctx, const char *name);
PRGM_API int prgm_cmd_dispatch(prgm_ctx_t *ctx, const char *name, int argc, char **argv);
PRGM_API size_t prgm_cmd_count(const prgm_ctx_t *ctx);
PRGM_API const prgm_cmd_t *prgm_cmd_at(const prgm_ctx_t *ctx, size_t index);

/* Plugins */
PRGM_API int prgm_plugin_register(prgm_ctx_t *ctx, const prgm_plugin_desc_t *desc);
PRGM_API int prgm_plugin_load(prgm_ctx_t *ctx, const char *path, unsigned int flags);
PRGM_API int prgm_plugin_load_dir(prgm_ctx_t *ctx, const char *dir_path, unsigned int flags);
PRGM_API int prgm_plugin_load_dirs(prgm_ctx_t *ctx, const char *const *dirs, size_t dir_count, unsigned int flags);
PRGM_API int prgm_plugin_unload(prgm_ctx_t *ctx, const char *name);
PRGM_API size_t prgm_plugin_count(const prgm_ctx_t *ctx);
PRGM_API const prgm_plugin_desc_t *prgm_plugin_at(const prgm_ctx_t *ctx, size_t index);
PRGM_API const prgm_plugin_desc_t *prgm_plugin_find(const prgm_ctx_t *ctx, const char *name);

#ifdef __cplusplus
}
#endif

#endif