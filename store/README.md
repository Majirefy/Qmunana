# Qmunana — BananaOS Store package

Store submission + release tooling for **Qmunana 1.2.0**.

## Versioning and branches

`VERSION` is the single source of truth. Use `MAJOR.MINOR.PATCH`.

- `main` — Store-ready releases only.
- `develop` — integration for the next release.
- `feature/<name>` / `fix/<name>` — one change, merged into `develop`.
- `release/<major>.<minor>` — stabilization; tag `v<version>` here.

Every Store release is a tag `vX.Y.Z` with asset
`Qmunana-X.Y.Z-aarch64.zip`. The catalog uses that tag/asset pattern, so a new
tag + asset is what makes the next update appear in BananaOS.

## Store-required content

| Content | Location / value |
|---|---|
| App id | `qmunana` |
| Tile name | `Qmunana` |
| Device | `rgds-plus` |
| Icon | `store/apps/qmunana/icon.png` (32×32) |
| Screenshots | `store/apps/qmunana/screen-*.png` (320×240) |
| Catalog entry | `store/catalog-entry.json` |
| Release asset | `Qmunana-{version}-aarch64.zip` |
| Package root | `Qmunana/` |
| Entry point | `launch.sh`, `bin/qmunana` |
| Version file | `VERSION` |
| Retained data | `data/`, `cache/` |
| Tile media | `assets/icon-256.png` |

The zip contains:

```text
Qmunana.sh
Qmunana/
  bin/qmunana
  launch.sh
  VERSION
  THIRD_PARTY_NOTICES.md
  assets/
  lib/mpv/
  lib/ass/
  lib/stubs/
  data/ cache/
```

The Store extracts only `Qmunana/`; `Qmunana.sh` is a Ports fallback.

The ready catalog branch is `Majirefy:store/qmunana` on the BananaLinux fork:
<https://github.com/Majirefy/BananaLinux/pull/new/store/qmunana>. It adds the entry and
`store/apps/qmunana/*`; a maintainer merge is the one-time Store activation.

## Build the release package

```sh
# one-time: stage runtime libs (not committed)
cp -a ../../Bilinana/store/runtime/. store/runtime/
make store-bin
./store/package.sh
./store/validate.sh dist/Qmunana-1.2.0-aarch64.zip
```

Upload the zip to GitHub release `v1.2.0`.

## First-time catalog merge

The Store lists apps from the BananaOS upstream catalog. One-time, merge
`store/catalog-entry.json` into that catalog (do not replace the whole catalog).
After that, publishing a new tag + asset with the same `id` is enough for the
Store to offer an update.

## Release checklist

- [x] `VERSION` and package `VERSION` match (1.2.0).
- [ ] `bin/qmunana` is aarch64 and starts from the extracted directory.
- [ ] `libmpv.so.2`, libass, stubs are present.
- [ ] `data/` + `cache/` are in `package.keep`.
- [ ] Catalog JSON validates; icon/screenshots decode; 320×240.
- [ ] Tag `vX.Y.Z` pushed; asset name matches.
- [ ] Merge catalog entry once; later updates only need tag+asset.

## Notes

- Qmunana is unofficial and needs internet for QQ Music APIs.
- It never bundles music; audio is streamed with libmpv.
- Login cookies stay in `data/`; no telemetry.
