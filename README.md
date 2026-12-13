# Tactility Lua apps

A custom [Tactility](https://tactility.one) app repository for the Lua runtime and
packaged Lua apps. GitHub Actions builds the runtime, turns every script in
`Scripts/` into an app, generates the [App Hub](https://tactility.one) catalog
files with [TactilityAppPublisher](https://github.com/TactilityProject/TactilityAppPublisher)
and deploys it to GitHub Pages.

## Repository layout

| Path | Purpose |
|---|---|
| `Apps/LuaRuntime` | The runtime package: `lua_runtime` module, the **Lua** companion, the hidden script runner and the **Lua Apps** manager. |
| `Scripts/*.lua` | Packaged as one app each, with the id `tactility.lua.<file name>`. |
| `tactility.properties` | The base SDK version (`sdk.version`). The git branch chooses the channel. |
| `Tools/release.py` | Release status: firmware channels, SDKs, apps branches and live catalogs. |
| `site/index.html` | The landing page for the Pages site. `apps/<catalog>/` is added next to it on deploy. |
| `.github/workflows/publish.yml` | Build, bundle and deploy. |

## Release channels

The firmware reads apps from a catalog per channel and SDK major version. The
branch you push to picks both:

| Branch | SDK that `tt` uses | Catalog | Publishes |
|---|---|---|---|
| `main` | `0.9.0-dev` (development) | none | no, it only builds |
| `beta` | newest `0.9.0-beta.N` | `apps/beta/0.9/` | yes |
| `stable` | `0.8.0` | `apps/stable/0.8/` | yes |

`main` is where development happens. Promote it by merging `main` into `beta`
and, when the firmware has a stable release, `beta` into `stable`:

```powershell
git checkout beta
git merge main
git push origin beta
```

Only pushes to `beta` or `stable` publish; pull requests and `main` just build.
A Pages deployment replaces the whole site, so each publish also copies the
other channel's last catalog from its Actions artifact. `apps/stable/<major>`
and `apps/beta/<major>` therefore stay online together, and the landing page
lists the stable catalog when there is one.

## Release status

`py Tools\release.py` compares the firmware channels, their published SDKs, the
apps branches and the live catalogs, and prints the next promotion or version
bump. Use `--ci` for the latest Actions result and `--check` to exit 1 on drift.
See [Tools/README.md](Tools/README.md).

## Use it on a device

1. Push to `beta` (or `stable`) and set **Settings → Pages → Source** to **GitHub Actions**.
   Pushes to `main` only build against the development SDK; they do not publish.
2. The site is `https://<user>.github.io/<repo>/`.
3. On the device, open **Software → App repositories** and add
   `https://<user>.github.io/<repo>/apps`.
4. Open **App Hub**: the runtime and the Lua apps are listed next to the
   official catalog.
5. Install **Lua Runtime** first. The packaged Lua apps need the runtime's
   module, and they embed the runner ELF from the build.

## Add a Lua app

Drop a script in `Scripts/` and push it to `main`; promote it to `beta` when it
should publish. The workflow packages it with the default name, id and icon of
the LuaRuntime package (the id comes from the file name). Put the version in the
script's leading comment block so App Hub offers updates:

```lua
-- @version 1.1.0
-- @code 2
```

`@code` is what the catalog compares, so bump it whenever the script changes;
`@version` is the name shown to users. Without the tags a script publishes as
`0.1.0`/`1`. For other custom metadata, package it by hand:

```powershell
py Apps/LuaRuntime/tools/lua-app/make_lua_app.py --script Scripts/my_app.lua `
  --name "My App" --id tactility.lua.myapp --version 1.0.0 --code 100 `
  --description "What it does" --output build/my_app.app
```

The generated manifest includes `description.short` (required by the
publisher) and the `target.sdk` of the runtime package. Keep every package on
the same catalog: the channel and SDK major version decide whether it lands in
`apps/beta/0.8/` or `apps/stable/0.8/`.

## Local build and publish

Requires the Tactility SDK and ESP-IDF, like the official apps repository.
`tt` picks the SDK from the current git branch (`main` → development,
`beta` → the newest beta, `stable` → release).

```powershell
# Runtime package
.\tt.ps1 app build --path Apps\LuaRuntime -a esp32p4

# One script package
py Apps\LuaRuntime\tools\lua-app\make_lua_app.py --script Scripts\hello.lua --output build\hello.app

# Catalog + site (needs a TactilityAppPublisher checkout next to this repo)
py ..\TactilityAppPublisher\apppublisher.py release build\release
py ..\TactilityAppPublisher\apppublisher.py publish pages build\release --catalog beta/0.8 --out site
```

The published folder follows the SDK: `0.8.0` → `apps/stable/0.8/`,
`0.8.0-beta.N` → `apps/beta/0.8/`, and a `-dev` SDK has no catalog so it is
never published.

Pull requests build and bundle without deploying, so a broken package is caught
before it reaches the site. Changed apps must bump `version.code` and
`version.name`, which the publisher checks.

## The Lua Apps manager

The runtime package includes a **Lua Apps** app (`tactility.luaapps`). It lists
every installed package whose id starts with `tactility.lua.`, opens them and
uninstalls them after a confirmation, so a device with many Lua apps stays
manageable.
