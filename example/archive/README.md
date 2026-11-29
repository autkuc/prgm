# Archive plugin for prgm (ABI v3)

Adds `pack` and `unpack` commands to `prgm` using `libarchive`.

## Building & Installing
```bash
make

# (Optional) Test loading without installing
prgm -m ./archive.so plugin info archive

# Install system-wide (readable/executable by all users, writable only with sudo):
sudo make install
```

Once installed in `<prefix>/<libdir>/prgm/plugins` (e.g. `/usr/local/lib64/prgm/plugins` or `/usr/lib64/prgm/plugins`), `prgm` will automatically detect and load `archive.so`, making `prgm pack`, `prgm unpack`, and `prgm plugin info archive` available.