# prgm

A minimal, fast project workspace manager intended for basic file tracking. It manages project directories inside named instances or filesystem roots and is extendable via shared-object plugins.

## Installing
Those on Fedora (and adjacent) can use my Copr repo to install the compiled binary directly:

```bash
# If you weren't using Copr before
dnf install dnf-plugins-core

dnf copr enable autkuc/unpatched
dnf install prgm
```

## Building & Installing

```bash
meson setup build
meson compile -C build
meson test -C build
sudo meson install -C build
```

## Usage

```text
prgm [-i instance] [-r path] [-m plugin] [-M dir] [--no-plugins] <command> [args...]
prgm [-h | --help] [-v | --version]
```

### Options

| Option | Description |
| :--- | :--- |
| `-i, --instance <name>` | Use the root path configured for the named instance |
| `-r, --root <path>` | Use an explicit directory root for project operations |
| `-m, --plugin <path>` | Load an explicit plugin (`.so`/`.dylib`/`.dll`); repeatable |
| `-M, --plugin-dir <dir>` | Load all plugins from the specified directory; repeatable |
| `--no-plugins` | Skip auto-loading plugins from standard system directories |
| `-v, --version` | Print version and ABI version numbers and exit |
| `-h, --help` | Display help, options, and all registered commands |

### Workspace Resolution

When running project or plugin commands that require a workspace root, `prgm` resolves it in order:

1. `-r, --root <path>` (created if missing)
2. `-i, --instance <name>`
3. Current working dir - if `cwd` is inside (or equal to) a registered instance's root, the longest matching instance is used automatically
4. `default` instance - fallback if an instance named `default` is registered

### Built-in Commands

- `create <name>` — Create a new project directory within the resolved workspace root.
- `rm <name>` — Recursively delete a project directory within the workspace root.
- `resolve <name>` — Print the absolute filesystem path for the given project.
- `list` — List all project directories under the active workspace root.
- `instance add <name> <path>` — Register a named instance mapping `name` to `path` (stored in the `user.prgm.roots` xattr on `$HOME`). Naming an instance `default` sets the fallback root when `-i`, `-r`, and `cwd` matching do not apply.
- `instance rm <name>` — Unregister a named instance.
- `instance list` — List all registered instances and their target paths.
- `plugin list` — List all loaded plugins, their versions, and summaries.
- `plugin info <name>` — Display metadata for a loaded plugin.
- `help [command]` — Display general usage or help for a specific command.

## Plugin Directories

- `/usr/local/lib/prgm/plugins/` (or `/usr/local/lib64/prgm/plugins/`): Persistent system-wide directory for locally installed third-party plugins (untouched by system package managers; writable only with root privileges).
- `/usr/lib/prgm/plugins/` (or `/usr/lib64/prgm/plugins/`): Distribution-managed plugin directory when `prgm` is installed as a system package.

## Writing a Plugin

Plugins are dynamic shared objects compiled against `prgm.h` that export a descriptor table via `PRGM_PLUGIN_EXPORT`:

```c
#include <prgm.h>

static int my_cmd(prgm_ctx_t *ctx, int argc, char **argv, void *ud) {
    (void)ctx; (void)argc; (void)argv; (void)ud;
    return PRGM_OK;
}

static const prgm_cmd_t cmds[] = {
    { "hello", "hello", "say hello", my_cmd, NULL, PRGM_CMD_NONE, NULL }
};

PRGM_PLUGIN_EXPORT({
    PRGM_PLUGIN_HEADER,
    .name          = "myplugin",
    .version       = "0.1.0",
    .summary       = "example plugin",
    .commands      = cmds,
    .command_count = PRGM_PLUGIN_ARRAY_LEN(cmds),
});
```

See [example/archive](file:///home/utku/projects/prgm/example/archive) and [example/wincomp](file:///home/utku/projects/prgm/example/wincomp) for complete plugin examples (including `prgm_ops_t` vtable wrapping).

## Examples

```bash
# Register an instance pointing to a development directory
prgm instance add dev ~/projects

# Create and resolve a project inside that instance
prgm -i dev create myapp
prgm -i dev resolve myapp

# Install a plugin system-wide
sudo cp myplugin.so /usr/local/lib/prgm/plugins/
prgm plugin list
```

See `man 1 prgm` and `man 3 libprgm` for full CLI and C API references.
