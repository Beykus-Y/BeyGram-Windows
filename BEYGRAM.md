# BeyGram Desktop

BeyGram Desktop is built on top of the official
[Telegram Desktop](https://github.com/telegramdesktop/tdesktop) source code.

The repository history is the real Telegram Desktop history: the initial
BeyGram branches are the upstream release commit plus a small number of
BeyGram-specific infrastructure commits. There is no squashed import of the
upstream sources.

## Base

| Item | Value |
| --- | --- |
| Upstream project | `telegramdesktop/tdesktop` |
| Base release | `v7.5.1` |
| Base commit | `ba156448df18114601c1ede75cfc7a654a553ed1` |
| App version | `7.5.1` (`Telegram/build/version`) |
| License | GPLv3 with OpenSSL exception (`LICENSE`, `LEGAL`) |

Telegram Desktop copyright notices and license files are kept unchanged. Any
BeyGram-specific code added later stays under the same license unless a file
says otherwise.

## Design

The first BeyGram visual identity slice covers the dialog header and composer.
Its tokens, constraints and future Windows check steps are in
[docs/beygram-chat-chrome.md](docs/beygram-chat-chrome.md).

## Branches

| Branch | Purpose |
| --- | --- |
| `upstream` | Clean upstream source tree at the selected release tag. Never contains BeyGram changes. |
| `main` | Stable BeyGram Desktop. Upstream release plus BeyGram infrastructure commits. |
| `DEV` | Main development branch. Feature and fix branches merge here first. |
| `feature/*` | Short-lived work branches, created from `DEV`. |
| `fix/*` | Short-lived bug-fix branches, created from `DEV`. |

`main` and `DEV` are protected against deletion and force pushes.

## Remotes

| Remote | URL |
| --- | --- |
| `origin` | `https://github.com/Beykus-Y/BeyGram-Windows.git` |
| `upstream` | `https://github.com/telegramdesktop/tdesktop.git` |

## Updating from upstream

Never rebase BeyGram branches onto upstream and never force-push `main`. Use a
merge so the BeyGram infrastructure commits stay intact and no history is
rewritten:

```bash
# 1. Get the new upstream state and tags.
git fetch upstream --tags

# 2. Pick the newest stable (non-prerelease) tag, e.g. v7.5.0.
#    Verify it on https://github.com/telegramdesktop/tdesktop/releases first.
git switch upstream
git merge --ff-only v7.5.0

# 3. Bring it into the stable branch (merge commit keeps BeyGram commits).
git switch main
git merge --no-ff upstream -m "chore: update Telegram Desktop base to v7.5.0"

# 4. Propagate to development.
git switch DEV
git merge --no-ff main

# 5. Verify the base and push.
git log -1 --format='%H %s' upstream
git push origin upstream main DEV
git submodule sync --recursive
git submodule update --init --recursive
```

After an upstream update, re-check the following before merging to `DEV`:

* `.github/workflows` still contains only `repo-checks.yml` (upstream release
  workflows must not be restored).
* Submodule pointers from the upstream commit are kept; do not update
  submodules to newer revisions as part of the merge.
* `Telegram/build/version` matches the merged tag.

## CI policy

All official Telegram Desktop workflows were removed because they depend on
Telegram's private infrastructure: code signing certificates, Apple
notarization credentials, Azure Key Vault, the canary bot token and WinGet
publishing. Running them in this repository is not possible and not desired.

The repository only runs `.github/workflows/repo-checks.yml`, which verifies
licenses, submodule gitlinks and the absence of Telegram release
infrastructure. Release builds are produced explicitly, out of band, following
`docs/building-win.md`, `docs/building-linux.md` and `docs/building-mac.md`.

## Building

Build instructions are upstream and unchanged:

* Windows: [`docs/building-win.md`](docs/building-win.md)
* Linux: [`docs/building-linux.md`](docs/building-linux.md)
* macOS: [`docs/building-mac.md`](docs/building-mac.md)

Submodules are required for every platform:

```bash
git submodule update --init --recursive
```

Building requires your own Telegram API credentials (`api_id` / `api_hash`);
they are not stored in the repository.