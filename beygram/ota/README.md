# BeyGram Desktop signed OTA (Windows x64)

This is separate from Telegram's update server, trust keys, updater executable,
and profile. Ordinary builds do not check for OTA. The branded Windows Release
with the four OTA settings below downloads a candidate in the background and
starts the validated version on the next ordinary start. It never replaces a
running executable or alters the install directory. Portable/custom profiles,
special command lines, elevated processes, other app profile names, and store
builds do not activate OTA.

## Release contract

Publish to Beykus-Y/BeyGram-Windows only, with prerelease tags
desktop-dev-<run_number> or non-prerelease desktop-stable-<run_number>. Stable
activation is deliberately rejected by CMake and the client in this PR. It
requires a separate profile or an explicitly designed migration policy. Tag number and compilable build number
must match. Release assets:

- BeyGram-win64-portable.zip: the full package, with BeyGram.exe at the root and
  any required runtime modules. No user state, Telegram.exe, or Updater.exe.
- BeyGram-win64-update.json: UTF-8 no BOM, exactly the fields below.
- BeyGram-win64-update.json.sig: raw binary signature of the exact JSON bytes.

Example (illustrative digest and size only):

    {"schema":1,"app":"beygram-desktop","channel":"dev","platform":"win64","build":42,"version":"0.0.1.0","tag":"desktop-dev-42","asset":"BeyGram-win64-portable.zip","size":1234567,"sha256":"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"}

Sign with RSA PKCS#1 v1.5 / SHA-256 using an owner-controlled RSA key of at
least 3072 bits. For example, at the isolated signing step:

    openssl dgst -sha256 -sign owner-ota-private.pem -out BeyGram-win64-update.json.sig BeyGram-win64-update.json

Do not publish the signing key or pass it to the build/PR job. Supply only the
trusted public SPKI PEM via BEYGRAM_OTA_PUBLIC_KEY_FILE, and pass
BEYGRAM_OTA_BUILD, BEYGRAM_OTA_CHANNEL, BEYGRAM_OTA_VERSION. Leave all four
defaults for an unsigned manual preview. The client does not fetch a key or
trust a checksum from an unsigned manifest. Rotation currently requires a new
trusted manual bootstrap; a lost/compromised key is not a recovery path.

Use HTTPS GitHub release URLs only. There is no tag override or server override
at runtime. Clients accept a strictly higher build on their compile-time
channel and will not select an older numeric product version. Test/stable do
not share an OTA cache. On an old executable, the highest started build in
the cache holds both the build number and product version, preventing automatic
reuse of an older version after newer code may
have changed the profile. A missing/corrupt replacement then requires a manual
latest build, not a profile reset.

## Installation behavior and acceptance

Packages and extracted versions live under the per-user LocalAppData
BeyGram Desktop/OTA-v1/<channel> directory, separate from the profile and
the original shortcut. Package size, signature, digest, ZIP paths and file
contents are checked before dispatch. DLLs/modules also come from the
authenticated ZIP; extra files in an existing staged tree cause refusal.
The original executable stays present as the bootstrap; stale cached versions
are not silently deleted. Initial releases should keep rollout to DEV and
watch cache size until a safe retention policy is added.

The PR checks compile and run the exact portable manifest verifier on Ubuntu
without the Windows SDK; this is a fast contract check, not a Windows build.
The Windows PR job can use a prior verified DEV cache if the exact trusted
base proves its native preparation recipe matches. It verifies the original
source, receiving job and SHA-256, restores read-only and uses the same pinned
Rust with rust-src. Before the first downloadable DEV ZIP it only builds/runs
the small Windows checks and the widget helper, not Telegram. Full A-to-B waits
for the exact base to publish and has a fresh Windows time budget. The OTA
job verifies the same fixed 32-GiB disposable-runner commit headroom as DEV
before compiling either fixture. Builds 42 and 43 reuse the same CMake/MSBuild
tree; only the generated OTA build identity changes. No cold
fallback or production cache writes are allowed. The test job runs test_beygram_ota_contract and
test_beygram_ota_archive with TDESKTOP_BUILD_UPDATE_TESTS=ON, followed by
two authenticated versions in an offline non-admin profile on the disposable
GitHub runner. It generates an ephemeral key and publishes no artifacts. The
smoke seeds the already downloaded package locally on purpose; it checks the
real client's signature rejection, safe installation and restart, not live
CDN connectivity. No purpose-built runtime network override is present.
For deferred rollout acceptance, use two signed numbered DEV builds with the
same test pin in an isolated Windows runner profile and no real Telegram
account. Verify cold launch, preserved profile marker, successful handoff,
no duplicate instance, an invalid signature/digest, an archive with a
disallowed path, a locked or corrupted target, a stale signed build, and a
stable-tag candidate. Separately verify that no configured trust means no
network request. Passing repository checks alone is not Windows compilation,
and a compiled binary alone is not OTA acceptance.
