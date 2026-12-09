# Symbol export audit

`lua_bootstrap` is a side-loaded ELF, so its references are resolved at load
time from the started modules' `DEFINE_MODULE_SYMBOL` tables. If a symbol is
missing from every table, the app fails to start even though it linked
successfully. That includes ESP-IDF functions that still have a header but are
no longer exported, such as `esp_crt_bundle_attach` after `esp_http_client` was
removed.

This tool compares the built runner's dynamic undefined symbols with the export
tables of the firmware checkout next to this repository:

```powershell
py Apps\LuaRuntime\tools\symbol-audit\symbol_audit.py --check
```

With a firmware checkout it audits **every** undefined symbol, whichever module
owns it. It finds the RISC-V `nm`, the runner ELF and `TactilityWork`
automatically. Use `--elf`, `--nm`, `--firmware`, `--symbols`, `--prefix` or
`--all` to override them.

When Lua/LVGL symbols are missing, `--fix` appends them to the right table:

```powershell
py Apps\LuaRuntime\tools\symbol-audit\symbol_audit.py --fix
```

Five important details:

1. `--fix` edits **TactilityWork**, not just the LuaRuntime app.
2. The firmware must be rebuilt after the module export table changes.
3. Run the audit **after** building the runner, not before.
4. Without a firmware checkout (for example in CI) only the `lv_`, `lvgl_`,
   `lua_`, `luaL_` and `luaopen_` prefixes are checked, against the two symbol
   tables in the app.
5. A clean audit is required before adding a new binding that uses LVGL APIs.
