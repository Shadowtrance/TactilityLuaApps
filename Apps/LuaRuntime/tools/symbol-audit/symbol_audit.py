#!/usr/bin/env python3
"""Audit the Lua runtime ELF's unresolved symbols against module exports.

The runtime apps are loaded on demand from the LuaRuntime package. At load time
their undefined symbols resolve through the started modules' symbol tables. A
symbol that is present at link time but absent from every table makes the module
fail to load, so this must stay clean.

This tool reads the built ELF's dynamic undefined symbols with `nm`, parses the
module symbol tables and reports the difference. When a firmware checkout is
available next to this repository, it audits every undefined symbol; otherwise
it checks the Lua/LVGL prefixes. `--fix` appends Lua/LVGL entries to the correct
table.

Examples:
    py Apps\\LuaRuntime\\tools\\symbol-audit\\symbol_audit.py --check
    py Apps\\LuaRuntime\\tools\\symbol-audit\\symbol_audit.py --fix
    py Apps\\LuaRuntime\\tools\\symbol-audit\\symbol_audit.py --elf path\\to\\lua_runtime.elf
"""

from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys
from pathlib import Path

RUNTIME_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_ELF = RUNTIME_ROOT / "build" / "package-intermediate" / "bin" / "esp32p4" / "lua_bootstrap.elf"
DEFAULT_RUNTIME_SYMBOLS = RUNTIME_ROOT / "lua_runtime" / "main" / "Source" / "symbols.c"
SYMBOL_RE = re.compile(r"DEFINE_MODULE_SYMBOL(?:_SIGNATURE)?\(\s*([A-Za-z_][A-Za-z0-9_]*)\s*[,)]")
TABLE_RE = re.compile(r"\{\s*\"([A-Za-z_][A-Za-z0-9_]*)\"")
NM_RE = re.compile(r"\bU\s+([A-Za-z_][A-Za-z0-9_]*)\s*$")
DEFAULT_PREFIXES = ("lv_", "lvgl_", "lua_", "luaL_", "luaopen_")


def find_firmware_root() -> Path | None:
    for parent in Path(__file__).resolve().parents:
        candidate = parent / "TactilityWork"
        if (candidate / "Modules").is_dir():
            return candidate
    return None


def find_firmware_symbols(root: Path) -> list[Path]:
    """The symbol tables whose exports app ELFs can resolve at load time (see app_esp32_symbol_resolver())."""
    return [
        *sorted(root.glob("Modules/*/source/symbols.c")),
        *sorted(root.glob("Modules/*/source/module.cpp")),
        *sorted(root.glob("Drivers/*/source/symbols.c")),
        *sorted(root.glob("Platforms/*/source/module.cpp")),
        *sorted(root.glob("Libraries/*/source/symbols.c")),
        root / "TactilityKernel" / "source" / "symbols.c",
    ]


def find_lvgl_symbols() -> Path | None:
    for parent in Path(__file__).resolve().parents:
        candidate = parent / "TactilityWork" / "Modules" / "lvgl-module" / "source" / "symbols.c"
        if candidate.exists():
            return candidate
    return None


def find_nm() -> Path | None:
    tools_path = os.environ.get("IDF_TOOLS_PATH")
    roots = [Path(tools_path)] if tools_path else []
    roots.extend([Path("C:/Espressif/tools"), Path.home() / ".espressif" / "tools"])
    candidates: list[Path] = []
    for root in roots:
        candidates.extend(root.glob("riscv32-esp-elf-*/riscv32-esp-elf/bin/riscv32-esp-elf-nm.exe"))
        candidates.extend(root.glob("riscv32-esp-elf/esp-*/riscv32-esp-elf/bin/riscv32-esp-elf-nm.exe"))
    if not candidates:
        return None

    def version_key(path: Path) -> tuple:
        match = re.search(r"esp-([0-9.]+)_", str(path))
        return tuple(int(part) for part in match.group(1).split(".")) if match else ()

    return max(candidates, key=version_key)


def undefined_symbols(nm: Path, elf: Path) -> list[str]:
    result = subprocess.run(
        [str(nm), "-D", "-u", str(elf)],
        capture_output=True,
        text=True,
        check=False,
    )
    output = (result.stdout or "") + (result.stderr or "")
    if "no symbols" in output.lower():
        result = subprocess.run(
            [str(nm), "-u", str(elf)],
            capture_output=True,
            text=True,
            check=False,
        )
        output = (result.stdout or "") + (result.stderr or "")

    names: set[str] = set()
    for line in output.splitlines():
        match = NM_RE.search(line)
        if match:
            names.add(match.group(1))
    return sorted(names)


def exported_symbols(paths: list[Path]) -> tuple[set[str], dict[str, Path]]:
    exported: set[str] = set()
    owners: dict[str, Path] = {}
    for path in paths:
        text = path.read_text(encoding="utf-8", errors="replace")
        names = set(SYMBOL_RE.findall(text)) | set(TABLE_RE.findall(text))
        for name in names:
            exported.add(name)
            owners.setdefault(name, path)
    return exported, owners


def owner_for(name: str, paths: list[Path]) -> Path | None:
    if name.startswith(("lv_", "lvgl_")):
        for path in paths:
            if "lvgl-module" in str(path):
                return path
    if name.startswith(("lua_", "luaL_", "luaopen_")):
        for path in paths:
            if "lua_runtime" in str(path):
                return path
    return None


def append_symbols(path: Path, names: list[str]) -> None:
    text = path.read_text(encoding="utf-8")
    marker = "    // Added by Apps/LuaRuntime/tools/symbol-audit\n"
    if marker not in text:
        insertion = marker + "".join(f"    DEFINE_MODULE_SYMBOL({name}),\n" for name in names)
        if "// GENERATED END" in text:
            text = text.replace("// GENERATED END", insertion + "// GENERATED END", 1)
        elif "MODULE_SYMBOL_TERMINATOR" in text:
            text = text.replace(
                "    MODULE_SYMBOL_TERMINATOR",
                insertion + "    MODULE_SYMBOL_TERMINATOR",
                1,
            )
        else:
            raise SystemExit(f"{path}: no insertion point found")
    else:
        # Add to the existing block, just before the next terminator.
        for name in names:
            entry = f"    DEFINE_MODULE_SYMBOL({name}),\n"
            if entry in text:
                continue
            if "// GENERATED END" in text:
                text = text.replace("// GENERATED END", entry + "// GENERATED END", 1)
            else:
                text = text.replace("    MODULE_SYMBOL_TERMINATOR", entry + "    MODULE_SYMBOL_TERMINATOR", 1)
    path.write_text(text, encoding="utf-8")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--elf", type=Path, default=DEFAULT_ELF)
    parser.add_argument(
        "--symbols",
        type=Path,
        action="append",
        help="symbols.c file to read (repeatable; defaults to lua_runtime + lvgl-module)",
    )
    parser.add_argument("--nm", type=Path, help="path to riscv32-esp-elf-nm")
    parser.add_argument("--prefix", action="append", help="symbol prefix to audit (repeatable; implies prefix mode)")
    parser.add_argument("--firmware", type=Path, help="firmware checkout with the module symbol tables (default: sibling TactilityWork)")
    parser.add_argument("--all", action="store_true", help="audit every undefined symbol, not only the Lua/LVGL prefixes")
    parser.add_argument("--fix", action="store_true", help="append missing symbols to the owning table")
    parser.add_argument("--check", action="store_true", help="exit 1 when symbols are missing")
    parser.add_argument("--json", action="store_true", help="print JSON")
    args = parser.parse_args()

    if not args.elf.exists():
        raise SystemExit(
            f"{args.elf}: missing. Build the LuaRuntime app first, or pass --elf."
        )

    firmware_root = args.firmware or find_firmware_root()
    # Every undefined symbol must resolve through a module's export table when the
    # firmware tree is available: a symbol that only exists in an IDF header
    # (e.g. esp_crt_bundle_attach) loads the ELF fine but fails on the device.
    all_symbols = not args.fix and (args.all or (firmware_root is not None and not args.prefix))

    symbol_files = list(args.symbols or [])
    if all_symbols and firmware_root is not None:
        symbol_files = find_firmware_symbols(firmware_root) + symbol_files
    if DEFAULT_RUNTIME_SYMBOLS.exists() and DEFAULT_RUNTIME_SYMBOLS not in symbol_files:
        symbol_files.append(DEFAULT_RUNTIME_SYMBOLS)
    lvgl_file = find_lvgl_symbols()
    if lvgl_file is not None and lvgl_file not in symbol_files:
        symbol_files.append(lvgl_file)
    for path in symbol_files:
        if not path.exists():
            raise SystemExit(f"{path}: no such symbols file")

    nm = args.nm or find_nm()
    if nm is None or not nm.exists():
        raise SystemExit("riscv32-esp-elf-nm not found; pass --nm")

    prefixes = tuple(args.prefix or DEFAULT_PREFIXES)
    undefined = undefined_symbols(nm, args.elf)
    if not all_symbols:
        undefined = [name for name in undefined if name.startswith(prefixes)]
    exported, _owners = exported_symbols(symbol_files)
    missing = sorted(set(undefined) - exported)

    if missing and args.fix:
        grouped: dict[Path, list[str]] = {}
        unresolved: list[str] = []
        for name in missing:
            path = owner_for(name, symbol_files)
            if path is None:
                unresolved.append(name)
            else:
                grouped.setdefault(path, []).append(name)
        for path, names in grouped.items():
            append_symbols(path, names)
            print(f"symbol audit: added {len(names)} symbol(s) to {path}")
        missing = unresolved
        if missing:
            print("symbol audit: no owning table for: " + ", ".join(missing))

    report = {
        "elf": str(args.elf),
        "symbols": [str(path) for path in symbol_files],
        "undefined": len(undefined),
        "exported": len(exported),
        "missing": missing,
    }
    if args.json:
        print(json.dumps(report, indent=2))
    else:
        print(
            f"symbol audit: {len(undefined)} undefined symbols, "
            f"{len(exported)} module exports, {len(missing)} missing"
        )
        for name in missing:
            print(f"  MISSING {name}")
        if not missing:
            print("symbol audit: every undefined symbol is exported")

    if missing and (args.check or not args.fix):
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
