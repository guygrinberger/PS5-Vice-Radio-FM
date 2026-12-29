# Release Process

## Version Bump Checklist

1. Update `RADIO_VERSION` in [src/player/radio_version.h](../src/player/radio_version.h).
2. Update `<meta name="vice-radio-version" content="X.Y.Z">` in [web/index.html](../web/index.html) to match `RADIO_VERSION` exactly (`tests/web_test.c` enforces this).
3. Run the complete local host verification suite:
   ```bash
   make test
   ```
4. Commit and push to `main`, verifying that the **Host tests** GitHub Action (`ci.yml`) is green.
5. Tag and publish the GitHub Release matching `v<RADIO_VERSION>`:
   ```bash
   git tag v1.0.0
   git push origin v1.0.0
   ```
   Or create the release via `gh release create v1.0.0`.
6. The **Release build** workflow (`.github/workflows/release.yml`) automatically:
   - Clones and builds `ps5-payload-dev/sdk` (`master` with PS5 **14.42** kernel support) + `mbedTLS` + `libcurl` (with DoH).
   - Compiles `gta6-vice-radio-fm.elf` (single-file release), `gta6-vice-radio-fm-player.elf`, and `gta6-vice-radio-fm-menu.elf`.
   - Computes `SHA256SUMS.txt` and uploads all ELFs + checksums directly to the GitHub Release.

## `ps5-mvfg` Note

`ps5-mvfg` is developed and released independently at [Swordpdf/ps5-mvfg](https://github.com/Swordpdf/ps5-mvfg) and is not rebuilt by this repository's CI. Users should obtain `ps5-mvfg` V0.10+ (or `ps5-fgng` with FM-radio bridge support) from its upstream releases.
