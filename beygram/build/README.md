# BeyGram Desktop build tooling

This directory holds BeyGram-specific packaging and build helpers. Upstream
build files stay untouched where possible; everything BeyGram adds is here or
is pinned in `beygram/README.md`.

* `build-windows.ps1` builds Windows x64 and produces
  `dist/BeyGram-<version>-win64-portable.zip`.
* `branding/generate_assets.py` regenerates the Desktop image assets from the
  BeyGram Android artwork in `branding/app_logo.png`.

The expected directory layout is the upstream one:

```text
<BuildPath>\
  tdesktop\          this repository
  Libraries\         prepared dependencies (Libraries\win64\Qt-6.12.1)
  ThirdParty\        prepared build tools
```

Preparing dependencies is done once with `Telegram\build\prepare\win.bat`. The
script then configures CMake with `DESKTOP_APP_DISABLE_AUTOUPDATE=ON` so the
official Telegram Desktop updater can never replace `BeyGram.exe`.

GitHub Actions builds and publishes are manual `workflow_dispatch` runs on
`DEV` in `.github/workflows/windows.yml`: choose `mode=build` to produce an
artifact, or `mode=publish` with the successful build `build_run_id` to
release that artifact without rebuilding. Windows PR checks also run the
verified host prerequisites and commit-headroom tests.