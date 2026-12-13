# Release manager

`release.py` shows whether the apps branches, the firmware channels and the
published catalogs agree. It is read-only.

The firmware and the apps both move through `main`, `beta` and `stable`, and
the app branch has to build against the SDK of the matching firmware channel:

| Apps branch | Firmware channel | SDK | Catalog |
|---|---|---|---|
| `main` | `main` | `0.9.0-dev` | none (build only) |
| `beta` | `beta` | `0.9.0-beta.N` | `apps/beta/0.9` |
| `stable` | `stable` | `0.8.0` | `apps/stable/0.8` |

Run it from the repository root:

```powershell
py tools\release.py
py tools\release.py --ci          # include the latest Actions result
py tools\release.py --fetch       # fetch the firmware remote and tags first
py tools\release.py --json        # for scripts
py tools\release.py --check       # exit 1 when a step is needed
```

It reads the sibling `TactilityWork` checkout (override with
`--firmware`), its `upstream` remote (or `origin`), the SDK CDN and the
published `apps.json` per catalog. Pass `--site` to check another Pages URL.

## What it checks

- Firmware branch head, `version.txt`, derived version and tag at head.
- Whether that SDK version exists on the CDN.
- Each apps branch's `tactility.properties` and the catalog it would publish.
- Whether that catalog is live and which Lua Runtime it contains.
- The next promotions or version bumps, in order.

It does not change branches, tags or versions. Promote with merges:

```powershell
# main -> beta
git checkout beta
git merge main
git push origin beta

# beta -> stable when the firmware releases 0.9.0
git checkout stable
git merge beta
git push origin stable
```

After a stable release, set `sdk.version` on `main` to the next version and
bump every app, as `0.9.0` did here.
