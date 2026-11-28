# `wincomp` plugin for prgm

Windows compatibility plugin using `prgm_ops_t` to enforce Windows-safe project names and provide Win32 path/Explorer helpers and native Win32 filesystem/Registry backends on `_WIN32`.

## Building

```bash
cl /nologo /O2 /W4 /LD /I..\..\include wincomp.c /link /LIBPATH:..\..\build prgm.lib shell32.lib advapi32.lib /OUT:wincomp.dll
```