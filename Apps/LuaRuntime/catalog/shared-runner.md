# Shared Lua runner — plan

Status: **Option 1 implemented as a local prototype** (firmware changes uncommitted).

## Goal

Install **one `lua_runner` binary per platform** with the LuaRuntime package and let
script packages use it instead of embedding their own copy.

Today every packaged Lua app contains `bin/<platform>/lua_runner.{elf,so}`. The
runner is ~120–165 kB depending on the build. That costs package size, install
time and — more importantly — ABI drift: a script built with an older runner can
load against a newer `lua_runtime` module and fail in confusing ways (`tactility.http`
missing, `abort()` in the runner, etc.). Those failures happened twice today.

## What the framework allows today

- A package manifest's `app.N.binary` is a **filename**, not a path:
  `app_package_manifest_is_valid_binary_name()` accepts only alphanumerics, `.`,
  `_` and `-`.
- The loaders resolve `<app install dir>/bin/<target>/<binary>.{elf,so}`.
- The app instance is the script app, so `lua_runner` already resolves the script
  as `<script app>/lua/main.lua` from `...`. A shared ELF would keep working
  without a script argument, because the app id/context still belongs to the
  script package.
- The app framework can pass start arguments (`AppStartContext.arguments`), but
  package manifests have no way to specify them, and the launcher starts by app id.

## Options

### 1. Binary provided by another package (implemented)

The app manifest gains an optional `app.N.binary.package=<package id>`. When it
is present, the `app.N.binary` filename is resolved from that package's install
directory instead of the script app's:

```properties
app.0.binary=lua_runner
app.0.binary.package=tactility.luaruntime
```

The package installs only `lua/`, `assets/`, icons and the manifest. The loaded
app id/context is still the script app, so `lua/main.lua` and its data directory
resolve to the script package.

Implemented locally:

- **Firmware** (`app-module`): `binary_package` field in `AppManifest` and
  `app.N.binary.package` parsing in v3 manifests; shared binary resolution in
  `manifest_set`; an app-id → install-directory registry filled at install and
  on the boot scan; `app_paths_get_install_directory()` lookup.
- **Packaging** (`make_lua_app.py`): `--shared-runner` omits `bin/` and writes
  `app.0.binary.package=tactility.luaruntime`; `--runner-package` overrides the
  id. Default packaging still embeds the runner.
- **Runtime**: no change. The runtime package already installs the runner.
- **Versioning**: `lua.runtime.api` is unchanged, so an old runtime is still
  detected before launch; a missing runtime package makes the launch fail with
  the existing "failed to start" error and works again after reinstalling.

Runner versioning: `lua.runtime.api` guards the interpreter module, not the
runner's luavgl bindings. A shared package therefore assumes a runtime package
whose `lua_runner` is at least as new as the script; rebuilding and installing
both in the same step (as the simulator/device flow does) keeps them in sync. A
future `requires.runner` field would make that explicit.

Firmware files changed (for the PR):

- `Modules/app-module/include/app/package_manifest.h`
- `Modules/app-module/source/package_manifest_parsing_v3.cpp`
- `Modules/app-module/private/app/private/manifest_set.h`
- `Modules/app-module/private/app/private/install_paths.h`
- `Modules/app-module/source/install.cpp`
- `Modules/app-module/source/manager.cpp`
- `Modules/app-module/source/paths.cpp`

Pros: no new process/task model, script packages shrink from ~2.5 MB to a few
hundred kB (the Weather package no longer carries the 164 kB runner), one runner
for all scripts. Cons: still loads the runner ELF per app launch; peak RAM is the
same. A shared app needs the runtime package installed; the install is not
recorded as a dependency yet.

### 2. Resident runner service module + thin app (best memory model)

A module owns the interpreter (and possibly the window) for the lifetime of the
system. Script apps become thin manifests that ask the service to open a script.

Work:

- A `lua_runner` **service module** that loads after LVGL, owns a Lua state and a
  root widget, and exposes `run(script_path, app_instance)`.
- A thin **runner app** (or the script app itself) that hosts the window and
  delegates the script to the service. The service must stay resident after the
  app closes.
- App-framework support for passing the script path/app id to the service and
  for the service to attach a window to the app's root.
- Error isolation (a script error must not take down the service), one script at
  a time, and cleanup of script-created widgets/descriptors.

Pros: one ELF load, one interpreter, lowest RAM, no per-package runner, no ABI
drift. Cons: largest design; the current `lua_runtime` module deliberately avoids
LVGL so it can load at boot, and a UI service adds lifecycle/architecture work.

### 3. Thin launcher + shared runner app (no firmware change)

Every script package still needs a binary, but it doesn't have to be the runner.
Ship a tiny `lua_launcher` (a few kB, app APIs only) in the LuaRuntime package
and let `make_lua_app.py` copy it into the script package instead of
`lua_runner`.

On launch the launcher:

1. reads its own app id/install dir (the script app is the topmost app),
2. starts the runtime package's hidden `lua.runner` app with arguments
   `[script path, script app id, script install dir]`,
3. closes itself.

The shared runner already accepts a script path as `argv[0]`. It needs two
small additions:

- use the script app's data directory for `tactility.settings` (the runtime
  currently derives it from the topmost app, which would be `lua.runner`), via a
  new `lua_runtime_set_data_directory()` in the LuaRuntime module;
- read the script package's `lua.runtime.api` and display name from the passed
  install dir.

Pros: no firmware change, no per-package 120–165 kB runner, one runner version
for all scripts, launcher tiles keep working. Cons: still one ELF load per
launch; a per-package tiny launcher binary; starting a second script while one
is open fails because the runner app is a singleton.

This is the realistic "stay inside LuaRuntime" option. Option 2 (resident UI
module) needs the module to load after LVGL, which is a firmware load-order
change, so it is out for now.

## Recommendation

If firmware changes are on the table, **Option 1** is the cleanest (no launcher
hop, no singleton restriction). If the work must stay inside the LuaRuntime
package, **Option 3** is the path: a tiny launcher per script package and the
shared `lua.runner` app. It keeps launcher tiles and removes the ABI drift; the
only real cost is the extra app hop and the singleton runner.

Option 2 (resident module) needs a module loaded after LVGL, which is a firmware
change; park it until we decide that a resident interpreter is worth the
framework work.

## Test results

Simulator (Linux): shared package installed without `bin/`; launch from the
launcher and the development shell; `.bin` images, HTTP and settings work.
Settings stay isolated per script app (Tokyo persisted across launches). Launcher
icon resolves to the script app. Reboot and two installed shared apps work.
Removing the runtime makes the launch fail cleanly, and reinstalling it plus a
reboot restores the launch.

Devices:

- **T-Deck** (s3, local firmware): shared Weather launches from a clean boot and
  renders the `.bin` UI. Package: 2.3 MB with the new four-set image assets,
  819 kB before the theme/asset variants.
- **Tab5** (p4, local firmware): shared Weather launches through the runtime's
  runner; heap 133 kB free after launch.
- **PaperS3**: e-paper layout and images verified with the embedded-runner
  package (its firmware predates the shared-binary change), in the mono/light
  appearance. The Now, Forecast and Settings views fit; chips replace the
  dropdowns; mono silhouettes and the chart are legible.

A runtime package can only be replaced while its module is unused. Installing it
while a Lua app is open fails with `the installed tactility.luaruntime can't be
replaced: resource busy`, so update the runtime from a clean boot before starting
a Lua app (or reboot afterwards).

Known limitation: a 32 kB app stack must fit in internal RAM. Starting a Lua app
*through the development shell* adds a `development-session` app, and on a
fragmented T-Deck heap the launch can fail with `Failed to allocate app` even
though ~110 kB is free; starting from the launcher (or with a smaller stack)
works. This is the existing app-scheduler behaviour, not the shared runner, but
it makes the dev-shell launch a poor memory test on the T-Deck.
