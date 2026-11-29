# lua-app

Package a Lua script as an installable Tactility app, so it gets a real
launcher tile, name, icon, version and uninstall — without compiling anything.

The package contains the script at `lua/main.lua` (and, with `--directory`, the
modules it requires), and names that file as its app binary. The **Lua Runtime
package** must be installed on the device: it registers the `.lua` handler and
supplies the interpreter module, so no runner is copied into the script package.

## Usage

```powershell
# Package a script (id and name are derived from the file name)
py Apps\LuaRuntime\tools\lua-app\make_lua_app.py --script my_script.lua

# Or a multi-file script directory (with main.lua and modules)
py Apps\LuaRuntime\tools\lua-app\make_lua_app.py --directory my_app --name "My App"

# Or set them explicitly
py Apps\LuaRuntime\tools\lua-app\make_lua_app.py --script dashboard.lua --name "Lua Dashboard" --id tactility.lua.dashboard

# Install it
tt app install tactility.lua.dashboard.app --host 192.168.0.245
```

The app appears in the launcher immediately after install and can be removed
through the usual app management.

## Package layout

```
manifest.properties         package/app metadata
icon.svg, icon_mono.svg     launcher icons (defaults to the Lua icons)
lua/main.lua                the script (or the entry of a --directory package)
lua/...                     modules copied from --directory, preserving paths
assets/...                  optional, with --assets DIR
```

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
| `--icon`, `--mono-icon` | launcher icons (a `--directory` package uses its own `icon.svg`/`icon_mono.svg` when present) |
| `--assets DIR` | copy a folder to `assets/` |
| `--ram` | `requires.ram` (default `1M`) |
| `--requires-api` | minimum Lua runtime API written as `lua.runtime.api` (default from the runtime header) |
| `--output` | output file (default `<id>.app`) |

## Caveats

- The Lua Runtime package must be installed; it provides the `.lua` handler, the
  runner and the interpreter module. Updating the runner only needs a runtime
  package update; script packages don't carry a copy.
- The script package has no platform binaries, so it is portable; the platform
  list is still written for compatibility metadata.
- The app id is limited to 32 characters and must be lowercase letters, digits,
  `.` and `-`.
