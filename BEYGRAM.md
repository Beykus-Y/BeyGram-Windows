# BeyGram Desktop

BeyGram Desktop is an unofficial desktop client built on the official
[Telegram Desktop](https://github.com/telegramdesktop/tdesktop) sources.
Telegram remains the name of the service, the protocol and the infrastructure;
BeyGram is not affiliated with Telegram.

The repository history is the real Telegram Desktop history: the BeyGram
branches are the upstream release commit plus a small number of BeyGram
commits. There is no squashed import of the upstream sources.

## Versions

| Item | Value | Where |
| --- | --- | --- |
| BeyGram Desktop version | `0.0.1.0` | `core/beygram.h`, `Telegram/build/version` |
| Telegram Desktop base | `7.5.1` | `Telegram/build/version`, `core/version.h` |
| Base commit | `ba156448df18114601c1ede75cfc7a654a553ed1` | git tag `v7.5.1` |
| Protocol / settings version | `7005001` | `core/version.h` (`AppVersion`) |

The BeyGram version is what the user sees (About box, Windows file metadata,
portable package name). `AppVersion` and `AppVersionStr` stay the upstream
values because they are sent to the server and used by local settings
compatibility checks. Technical diagnostics (`log.txt`) print both.

## Branches

| Branch | Purpose |
| --- | --- |
| `upstream` | Clean upstream source tree at the selected release tag. Never contains BeyGram changes. |
| `main` | Stable BeyGram Desktop. Upstream release plus BeyGram infrastructure commits. |
| `DEV` | Main development branch. Feature and fix branches merge here first. |
| `feature/*` | Short-lived work branches, created from `DEV`. |
| `fix/*` | Short-lived bug-fix branches, created from `DEV`. |

`main`, `DEV` and `upstream` are protected against deletion and force pushes.

## Remotes

| Remote | URL |
| --- | --- |
| `origin` | `https://github.com/Beykus-Y/BeyGram-Windows.git` |
| `upstream` | `https://github.com/telegramdesktop/tdesktop.git` |

## Updating from upstream

Never rebase BeyGram branches onto upstream and never force-push `main`. Use a
merge so the BeyGram commits stay intact and no history is rewritten:

```bash
git fetch upstream --tags

# newest stable (non-prerelease) tag, e.g. v7.5.0
git switch upstream
git merge --ff-only v7.5.0

git switch main
git merge --no-ff upstream -m "chore: update Telegram Desktop base to v7.5.0"

git switch DEV
git merge --no-ff main

git push origin upstream main DEV
git submodule sync --recursive
git submodule update --init --recursive
```

After an update:

* `.github/workflows` must still contain only BeyGram workflows
  (`repo-checks.yml`, `windows.yml`); upstream release workflows must not be
  restored.
* Submodule pointers must match the upstream commit; do not bump submodules.
* `Telegram/build/version` must keep `AppVersion*` on the merged upstream
  values and only change `BeyGramBaseVersion`.

## Branding integration points

Everything user-visible is derived from `core/version.h` and
`core/beygram.h`. The full list of files BeyGram branding touches:

| File | What it controls |
| --- | --- |
| `Telegram/SourceFiles/core/beygram.h` | BeyGram version, Windows AppUserModelID, project links |
| `Telegram/SourceFiles/core/version.h` | `AppName`, `AppFile`, `AppId`, legacy data folder name |
| `Telegram/SourceFiles/config.h` | fixed application GUID for single-instance names |
| `Telegram/SourceFiles/core/launcher.cpp` | Qt application name, and so the QStandardPaths data folder |
| `Telegram/SourceFiles/core/application.cpp` | URL scheme display names; automatic `tg://` registration is disabled |
| `Telegram/SourceFiles/boxes/about_box.cpp` | About box title, versions, links, unofficial-client note |
| `Telegram/SourceFiles/window/main_window.cpp` | window title fallback |
| `Telegram/SourceFiles/window/window_main_menu.cpp` | main menu product name and link |
| `Telegram/SourceFiles/window/window_saved_windows.cpp` | restored window titles |
| `Telegram/SourceFiles/window/window_restore_shell.cpp` | restore placeholder title |
| `Telegram/SourceFiles/window/notifications_manager_default.cpp` | notification title without a name |
| `Telegram/SourceFiles/settings/sections/settings_notifications.cpp` | notification preview title |
| `Telegram/SourceFiles/intro/intro_start.cpp` | login screen title |
| `Telegram/SourceFiles/intro/intro.style` | login cover logo |
| `Telegram/SourceFiles/api/api_authorizations.cpp` | device name for official API IDs (left as upstream) |
| `Telegram/SourceFiles/platform/win/windows_app_user_model_id.cpp` | AppUserModelID, start menu shortcut names |
| `Telegram/SourceFiles/platform/win/windows_toast_activator.h` | toast activator CLSID |
| `Telegram/SourceFiles/platform/win/specific_win.cpp` | send-to/autorun shortcut descriptions |
| `Telegram/SourceFiles/core/crash_report_window.cpp` | crash reporter title |
| `Telegram/SourceFiles/core/external_control.cpp` | local control error texts |
| `Telegram/Resources/langs/lang.strings` | user-visible product strings |
| `Telegram/Resources/winrc/Telegram.rc` | Windows file metadata and icon |
| `Telegram/Resources/winrc/Updater.rc` | updater file metadata |
| `Telegram/Resources/art/*` | application icons, in-app logo, installer icon |
| `Telegram/Resources/icons/intro*`, `tray_*` | login screen logo and tray icons |
| `Telegram/build/setup.iss` | Windows installer metadata, folder and shortcut names |
| `Telegram/CMakeLists.txt` | output executable name, macOS bundle identifier |

The image assets are generated from the BeyGram Android artwork by
`beygram/branding/generate_assets.py`; do not hand-edit them. The visual
identity slice (Warm/Graphite/AMOLED palettes, contrast rules and desktop
theme wiring) is described in `docs/beygram-desktop-appearance.md`; its
`.tdesktop-theme` resources are generated by `beygram/theme/generate_theme.py`.

## Isolation from Telegram Desktop

| Area | BeyGram value |
| --- | --- |
| Executable | `BeyGram.exe` |
| Data folder | `%APPDATA%\BeyGram Desktop` |
| QStandardPaths folder | `%APPDATA%\BeyGramDesktop` |
| Installer AppId | `{D8BC1A0E-3993-456E-8DC0-F5D891C562E6}` |
| AppUserModelID | `BeyGram.BeyGramDesktop` |
| Single-instance GUID | `{D8BC1A0E-3993-456E-8DC0-F5D891C562E6}` |
| Toast activator CLSID | `2C7B0E64-7E69-4B4B-9C43-1F3B7B2B5D0A` |
| Start menu / desktop shortcuts | `BeyGram.lnk` in `BeyGram Desktop` |
| `tg://` registration | not registered automatically; remains with the official client |
| Updater | disabled at compile time with `DESKTOP_APP_DISABLE_AUTOUPDATE=ON` |
| Crash reports | local dumps in `tdata\dumps`, same as upstream; no upload |

Because the executable path, data folder and GUID differ, the two clients use
different lock files and different local IPC server names and can run at the
same time. Windows defaults to its dedicated AppData profile, not to
`tdata` beside the executable. An existing profile in the dedicated
BeyGram AppData folder remains in use. An explicit `-workdir` must be empty
on first use or contain a marker created by BeyGram. Redirected profile
folders are refused. Old unmarked portable data stays where it is. If
you know an isolated older directory belongs only to BeyGram and still
has its original startup log and profile tag, back it up and run
`BeyGram.exe -workdir "<old BeyGram folder>" -adopt-beygram-profile`.
BeyGram checks that the log identifies BeyGram and the same folder.
Evidence of a co-located Telegram executable or portable folder stops
startup, even in a marked or default profile. Continue to
use `-workdir` for that folder on later launches. Do not copy a Telegram
Desktop profile into BeyGram's AppData folder. Windows uninstall keeps user data and
removes only the files and shortcuts recorded by the installer.

## Telegram API credentials

The build requires `api_id` / `api_hash`. BeyGram does not ship or use the
official client credentials.

* Owner action: create an application at <https://my.telegram.org/apps> and
  keep the pair out of git.
* Local build: `$env:BEYGRAM_API_ID` / `$env:BEYGRAM_API_HASH`, or
  `-ApiId` / `-ApiHash`.
* CI: repository secrets `BEYGRAM_API_ID` and `BEYGRAM_API_HASH`.
* Local test builds may use the documented Telegram test credentials with
  `-UseTestCredentials -SkipPackage` (`17349` / `344583e45741c457fe1862106095a5eb`); they are
  rate limited and must never be shipped.

## Building

Upstream instructions stay valid: `docs/building-win.md`,
`docs/building-linux.md`, `docs/building-mac.md`.

Windows x64 uses Visual Studio 2026, MSVC 14.44 and SDK 26100.
With the upstream dependency layout, launch this from the checkout:

```powershell
.\beygram\build\build-windows.ps1 -Configuration Release -PortableOnly
```

The script compiles BeyGram.exe and the v7.5.1 widget helper, then produces
dist/BeyGram-win64-portable.zip. Extract it into an empty folder and run
BeyGram.exe. It does not import Telegram Desktop data or use Telegram's
updater.

Windows packages are built only by a manual GitHub Actions run on the `DEV`
branch (`BeyGram Desktop Windows DEV` -> Run workflow -> `mode=build`). The
run checks out the exact SHA, builds and checks the ZIP, cold-starts it with a
new profile and no account, and uploads the verified package artifact plus its
promotion receipt. Pushing to `DEV` does not start a build or publish.

To release a completed build without rebuilding, start a manual run on `DEV`
with `mode=publish` and `build_run_id` set to the successful build run ID. It
downloads that run's immutable artifact, verifies its checksum and build stamp,
and publishes `desktop-dev-<build run number>` with `SHA256SUMS.txt` (plus the
signed update manifest when DEV OTA is enabled). The Windows build requires
repository secrets `BEYGRAM_API_ID` and `BEYGRAM_API_HASH`. A missing secret
fails the build; the public test credentials are not used in CI.

The GitHub OTA client remains off in manual packages. Set the repository
variable BEYGRAM_OTA_DEV_ENABLED=true only after the client is merged and
its update/rollback path passes Windows verification. The build receives the
owner-provisioned RSA 3072 SPKI PEM via BEYGRAM_OTA_DEV_PUBLIC_KEY_PEM
(repository variable); only the release job receives the matching private key
from BEYGRAM_OTA_DEV_PRIVATE_KEY_PEM (repository secret). A missing or
mismatched key fails publication; no unsigned manifest is published.

## Licenses

Telegram Desktop copyright notices and license files are kept unchanged
(`LICENSE`, `LEGAL`, GPLv3 with OpenSSL exception). BeyGram additions are
licensed the same way.

## Not part of this stage

On `main`, BG Mix, BG Beat, BG Rhythm, BG Wave, BG Canvas, BG Lyrics, Yandex Music,
Liquid Glass, a global interface redesign and a BeyGram updater were deferred.

### BeyGram Windows 2.0 (`feature/beygram-2.0-parity`)

The `feature/beygram-2.0-parity` branch introduces the foundational architecture
and modules for Android parity (pending full Windows MSVC compile/runtime
verification):

* **Parity Matrix & Unverified Checklist:** `docs/beygram-2.0-parity-matrix.md` and `docs/beygram-2.0-unverified-changes.md`
* **Safe Config Loader:** `core/beygram_config.{h,cpp}` + `.env.example`
* **Design System v2 & Glass:** `ui/beygram/beygram_design_system.{h,cpp}`, `ui/beygram/beygram_glass.{h,cpp}`, `settings/sections/settings_beygram_appearance.{h,cpp}`
* **BeyGram Music 2.0 & Yandex Music:** `beygram/music/*` (OAuth Device Flow, DPAPI session storage, BG Kinetic / LRC / LRCLIB lyrics, 10-band EQ, BG Mix, BG Wave, SMTC)
* **BeyGram Network (Mihomo):** `beygram/network/*` + `docs/beygram-2.0-network-adr.md` + `settings/sections/settings_beygram_network.{h,cpp}`
* **Stealth 2.0, Trigger Words, Diagnostics & Hub:** `beygram/features/*`, `settings/sections/settings_beygram_hub.{h,cpp}`
## Known gaps

* Cloud language packs still carry official "Telegram Desktop" self-references
  for languages other than English (the built-in base language). A BeyGram
  language overlay is a separate follow-up.
* Linux and macOS identifiers (desktop file id, bundle id, icons) are renamed
  consistently with the sources, but the first pipeline targets only Windows x64.
* The built-in Telegram updater is disabled, not replaced. The separate signed
  GitHub OTA client is documented in `beygram/ota/README.md`; it is inactive
  in manual builds until the DEV trust pin is provisioned and Windows
  acceptance passes.
### Non-English Visual Studio

`ffmpeg`'s `configure` detects MSVC by an English compiler banner (`grep -q
^Microsoft`). With a localized Visual Studio the banner starts with a
translated word, the detection falls back to a GCC-like command line and the
stage fails with "C compiler test failed". The build environment used here
applies this to the ffmpeg checkout before its stage:

```bash
sed -i "s/^Microsoft/Microsoft/g" configure
```

An English Visual Studio language pack avoids the workaround.

## DEV promotion review

The main PR's read-only `Exact Windows DEV promotion evidence` job requires
successful manual packaging and cold start from a trusted `DEV`
`workflow_dispatch` run on the exact reviewed head and an identical proposed
merge tree, plus a published release matching its build receipt. It compares
the prerelease tag, ZIP size and SHA-256, and the actual published checksum
file against a receipt from that exact Windows run and attempt, produced after
smoke. The GitHub receipt artifact expires after 30 days. If no manual Windows
build run exists yet, start one on `DEV` (`mode=build`), then publish it
(`mode=publish`). Draft reviews and the read-only check do not publish or
enable OTA.
