# lua-app

Package a Lua script as an installable Tactility app, so it gets a real
launcher tile, name, icon, version and uninstall — without compiling the script.

The package contains the script at `lua/main.lua` (and, with `--directory`, the
modules it requires) plus the tiny `lua_bootstrap` binary for each target
platform. The bootstrap asks the installed **Lua Runtime** module to run the
script, so every app ships the same ~2 KB ELF on ESP and the interpreter/UI stay
in one place.

## Usage

```powershell
# Build the runtime first: it supplies the bootstrap binary for the platforms below
tt app build --path Apps\LuaRuntime -a esp32p4

# Package a script (id and name are derived from the file name)
py Apps\LuaRuntime\tools\lua-app\make_lua_app.py --script my_script.lua --platform esp32p4

# Or a multi-file script directory (with main.lua and modules)
py Apps\LuaRuntime\tools\lua-app\make_lua_app.py --directory my_app --name "My App" --platform esp32p4

# Or set them explicitly
py Apps\LuaRuntime\tools\lua-app\make_lua_app.py --script dashboard.lua --name "Lua Dashboard" --id tactility.lua.dashboard --platform esp32p4

# Install it
tt app install tactility.lua.dashboard.app --host 192.168.0.245
```

## Package layout

```
manifest.properties                  package/app metadata
icon.svg, icon_mono.svg              launcher icons (defaults to the Lua icons)
bin/<platform>/lua_bootstrap.elf     tiny native app (`.so` on linux-x86_64)
lua/main.lua                         the script (or the entry of a --directory package)
lua/...                              modules copied from --directory, preserving paths
assets/...                           optional, with --assets DIR
```

The bootstrap is read from the built Lua Runtime package
(`Apps/LuaRuntime/build/tactility.luaruntime.app` by default, or `--runtime-app`).
Build the runtime for every platform you pass to `--platform`; the tool fails with
a clear message when a platform is missing.

The script receives its install directory as the chunk's vararg, so assets
resolve the same from the package:

```lua
local app_dir = ...
local file = io.open(app_dir .. "/assets/data.txt", "r")
```

## Options

| Option | Meaning |
| --- | --- |
| `--script FILE` | package one Lua script (copied to `lua/main.lua`) |
| `--directory DIR` | package a directory with `main.lua`, preserving subdirectories |
| `--name NAME` | launcher name (default: title-cased file name) |
| `--id ID` | package and app id (default: `tactility.lua.<file-name>`) |
| `--version`, `--code` | app version (default `0.1.0`, `1`) |
| `--description` | launcher description |
| `--platform` | target platform, repeatable (default `esp32p4`) |
| `--runtime-app` | built Lua Runtime `.app` that supplies the bootstrap |
| `--icon`, `--mono-icon` | launcher icons (a `--directory` package uses its own `icon.svg`/`icon_mono.svg` when present) |
| `--assets DIR` | copy a folder to `assets/` |
| `--ram` | `requires.ram` (default `1M`) |
| `--requires-api` | minimum Lua runtime API written as `lua.runtime.api` (default from the runtime header) |
| `--output` | output file (default `<id>.app`) |

## Caveats

- The Lua Runtime package must be installed; it provides the `.lua` handler for
  loose scripts and the module that runs packaged apps.
- The bootstrap binary is per platform, but it is tiny and generic. Updating the
  runtime (interpreter, bindings, window) does not require repackaging the app.
- The app id is limited to 32 characters and must be lowercase letters, digits
  and `.` (the firmware rejects dashes).
