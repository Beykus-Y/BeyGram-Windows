# BeyGram Desktop agent guide

This repository is BeyGram Desktop: an unofficial Telegram Desktop based
client. The upstream sources, build system and licenses are kept intact; all
BeyGram-specific changes are small, centralized and documented.

Read `BEYGRAM.md` before changing branding, identity or build files. The
upstream area atlas is `Telegram/SourceFiles/AGENTS.md`; per-directory
`AGENTS.md` files describe the areas they cover.

## Invariants

* Telegram stays the name of the service, protocol and infrastructure. Never
  rename MTProto classes, API schemas, network contracts, data formats or
  upstream copyright notices.
* BeyGram Desktop must never take over data, single-instance IPC, shortcuts,
  the `tg://` registration or the updater of the official Telegram Desktop.
* Every BeyGram identity value lives in `Telegram/SourceFiles/core/beygram.h`
  or in the handful of files listed in `BEYGRAM.md`; do not spread new
  constants across upstream sources.
* `upstream` is a pure upstream branch. Never commit to it and never rewrite
  `main`. Upstream updates are merged, never rebased.

## Build

Windows x64 build layout (upstream layout, path without spaces):

```text
<BuildPath>\tdesktop      this checkout
<BuildPath>\Libraries     prepared dependencies
<BuildPath>\ThirdParty    prepared build tools
```

```powershell
.\beygram\build\build-windows.ps1 -UseTestCredentials -SkipDependencies
```

`-UseTestCredentials` uses the documented Telegram test credentials and is for
local runs only. Real builds take `BEYGRAM_API_ID` / `BEYGRAM_API_HASH` from
the environment or `-ApiId` / `-ApiHash`; never commit credentials.

The build passes `DESKTOP_APP_DISABLE_AUTOUPDATE=ON`, so the official Telegram
Desktop updater cannot replace `BeyGram.exe`.

## Text and commits

* Keep project text files CRLF on Windows and UTF-8 without BOM.
* Commit subjects are one concise line; the body only when the subject cannot
  carry the change.
* Keep branding, isolation and build-infrastructure changes in separate
  commits.
* Do not add co-author or tool attribution trailers.

## Licenses

GPLv3 with OpenSSL exception, as upstream. `LICENSE` and `LEGAL` stay
unchanged. BeyGram additions are under the same license.