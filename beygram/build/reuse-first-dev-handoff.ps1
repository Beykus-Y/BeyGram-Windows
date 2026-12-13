# A one-time warm handoff for the first DEV build. Provenance:
# run 48813653357 attempt 1 (push on DEV), prepare 150083408061 succeeded;
# receiving job 150153919169 successfully restored and verified this digest.
$ErrorActionPreference = 'Stop'
# Git failures are handled explicitly and must never publish cache outputs.
$PSNativeCommandUseErrorActionPreference = $false
$origin = '38f08079f9072a3c703f12b3b38886f2f1b50e24'
$key = "beygram-win-build-handoff-v1-48813653357-1-$origin"
$digest = 'f0d57f942cf1a07d1dd9ecdc212ffcd2dfdcc3c2066ba2628129c321dcd1c0ae'
$allowed = @(
    '.github/workflows/repo-checks.yml',
    '.github/workflows/windows.yml',
    'beygram/build/build-windows.ps1',
    'beygram/build/ensure-widget-rust.ps1',
    'beygram/build/windows-compile-options.cmake',
    'beygram/build/tests/windows-pch/CMakeLists.txt',
    'beygram/build/telemetry.ps1',
    'beygram/build/tests/test-build-telemetry.ps1',
    'beygram/build/probe-commit-headroom.ps1',
    'beygram/build/tests/test-commit-headroom.ps1',
    'beygram/build/reuse-first-dev-handoff.ps1'
)
function Write-BeygramHandoffRejection {
    param([string]$Code)
    Write-Host "Not eligible for the pinned DEV dependency handoff ($Code); use cold preparation."
}

function Test-BeygramPinnedOrigin {
    # cat-file --batch-check reports a missing object explicitly with exit 0.
    # An unexpected response (including a present non-commit) is not a cache miss.
    $identity = $origin | git --no-lazy-fetch cat-file '--batch-check=%(objectname) %(objecttype)' 2>$null
    if ($LASTEXITCODE -ne 0 -or $identity -cnotin @("$origin missing", "$origin commit")) {
        throw 'PINNED_ORIGIN_IDENTITY_INVALID'
    }
    return $identity -ceq "$origin commit"
}

$checkedOutHead = git rev-parse --verify 'HEAD^{commit}' 2>$null
if ($LASTEXITCODE -ne 0 -or $checkedOutHead -cnotmatch '^[0-9a-f]{40}$') {
    throw 'HEAD_UNAVAILABLE'
}

$originObject = ($origin + '^{commit}')
if (-not (Test-BeygramPinnedOrigin)) {
    $shallow = git rev-parse --is-shallow-repository 2>$null
    if ($LASTEXITCODE -ne 0 -or $shallow -cnotin @('true', 'false')) {
        throw 'SHALLOW_STATE_UNAVAILABLE'
    }
    if ($shallow -ceq 'true') {
        # The old origin may be outside the bounded history of a synthetic
        # PR merge. Fetch only this checkout's verified SHA to depth 5.
        git -c protocol.version=2 fetch --quiet --depth=5 --no-tags --no-recurse-submodules origin $checkedOutHead *> $null
        if ($LASTEXITCODE -ne 0) {
            throw 'PINNED_HISTORY_FETCH_FAILED'
        }
        $fetchedHead = git rev-parse --verify 'FETCH_HEAD^{commit}' 2>$null
        if ($LASTEXITCODE -ne 0 -or $fetchedHead -cne $checkedOutHead) {
            throw 'FETCHED_HEAD_MISMATCH'
        }
    }
    if (-not (Test-BeygramPinnedOrigin)) {
        Write-BeygramHandoffRejection 'PINNED_ORIGIN_MISSING'
        exit 0
    }
}
$verifiedOrigin = git rev-parse --verify $originObject 2>$null
if ($LASTEXITCODE -ne 0 -or $verifiedOrigin -cne $origin) {
    throw 'PINNED_ORIGIN_IDENTITY_INVALID'
}
git merge-base --is-ancestor $origin $checkedOutHead 2>$null
if ($LASTEXITCODE -eq 1) {
    Write-BeygramHandoffRejection 'PINNED_ORIGIN_NOT_PROVEN_ANCESTOR'
    exit 0
}
if ($LASTEXITCODE -ne 0) {
    throw 'PINNED_ORIGIN_ANCESTRY_UNAVAILABLE'
}

$changed = @(git diff --name-only $origin $checkedOutHead -- 2>$null)
if ($LASTEXITCODE -ne 0) {
    throw 'SOURCE_DIFF_UNAVAILABLE'
}
if (@($changed | Where-Object { $_ -cnotin $allowed }).Count -ne 0) {
    Write-BeygramHandoffRejection 'SOURCE_DIFF_NOT_ALLOWLISTED'
    exit 0
}
$currentBuild = git rev-parse 'HEAD:beygram/build/build-windows.ps1' 2>$null
if ($LASTEXITCODE -ne 0 -or $currentBuild -cnotmatch '^[0-9a-f]{40}$') {
    throw 'BUILD_SCRIPT_IDENTITY_UNAVAILABLE'
}
if ($currentBuild -cne '1e250b976f8f952fad828a8d39321d615f7a1894') {
    Write-BeygramHandoffRejection 'BUILD_SCRIPT_PIN_MISMATCH'
    exit 0
}

# Require byte-equivalent production -PrepareOnly execution.
$build = 'beygram/build/build-windows.ps1'
$beforeLines = @(git show ('{0}:{1}' -f $origin, $build) 2>$null)
if ($LASTEXITCODE -ne 0) {
    throw 'PREPARE_BLOCK_UNAVAILABLE'
}
$afterLines = @(git show ('HEAD:{0}' -f $build) 2>$null)
if ($LASTEXITCODE -ne 0) {
    throw 'PREPARE_BLOCK_UNAVAILABLE'
}
$before = [string]::Join([Environment]::NewLine, $beforeLines)
$after = [string]::Join([Environment]::NewLine, $afterLines)
$start = '$vswhere ='
$end = 'if ($PrepareOnly) { return }'
$beforeBlock = $before.IndexOf($start)
$afterBlock = $after.IndexOf($start)
$beforeEnd = $before.IndexOf($end)
$afterEnd = $after.IndexOf($end)
if ($beforeBlock -lt 0 -or $afterBlock -lt 0 -or $beforeEnd -le $beforeBlock -or
    $afterEnd -le $afterBlock) {
    throw 'PREPARE_BLOCK_UNAVAILABLE'
}
if ($before.Substring($beforeBlock, $beforeEnd - $beforeBlock) -cne
    $after.Substring($afterBlock, $afterEnd - $afterBlock)) {
    Write-BeygramHandoffRejection 'PREPARE_BLOCK_MISMATCH'
    exit 0
}

"key=$key" >> $env:GITHUB_OUTPUT
"sha256=$digest" >> $env:GITHUB_OUTPUT
Write-Host "Eligible for verified DEV dependency reuse from $origin."
