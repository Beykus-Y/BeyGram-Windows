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
    Write-Host "Not eligible for the pinned DEV dependency handoff ($Code)."
}

$checkedOutHead = git rev-parse --verify 'HEAD^{commit}' 2>$null
if ($LASTEXITCODE -ne 0 -or $checkedOutHead -cnotmatch '^[0-9a-f]{40}$') {
    Write-BeygramHandoffRejection 'HEAD_UNAVAILABLE'
    return
}

$originObject = ($origin + '^{commit}')
git cat-file -e $originObject 2>$null
if ($LASTEXITCODE -ne 0) {
    $shallow = git rev-parse --is-shallow-repository 2>$null
    if ($LASTEXITCODE -ne 0 -or $shallow -cne 'true') {
        Write-BeygramHandoffRejection 'PINNED_ORIGIN_MISSING'
        return
    }

    # The origin sits four parent edges behind the proposed #33 merge
    # and DEV squash. Fetch only this checkout's verified SHA to depth 5.
    git -c protocol.version=2 fetch --quiet --depth=5 --no-tags --no-recurse-submodules origin $checkedOutHead *> $null
    if ($LASTEXITCODE -ne 0) {
        Write-BeygramHandoffRejection 'PINNED_HISTORY_FETCH_FAILED'
        return
    }
    $fetchedHead = git rev-parse --verify 'FETCH_HEAD^{commit}' 2>$null
    if ($LASTEXITCODE -ne 0 -or $fetchedHead -cne $checkedOutHead) {
        Write-BeygramHandoffRejection 'FETCHED_HEAD_MISMATCH'
        return
    }
}
$verifiedOrigin = git rev-parse --verify $originObject 2>$null
if ($LASTEXITCODE -ne 0 -or $verifiedOrigin -cne $origin) {
    Write-BeygramHandoffRejection 'PINNED_ORIGIN_MISSING'
    return
}
git merge-base --is-ancestor $origin $checkedOutHead 2>$null
if ($LASTEXITCODE -ne 0) {
    Write-BeygramHandoffRejection 'PINNED_ORIGIN_NOT_PROVEN_ANCESTOR'
    return
}

$changed = @(git diff --name-only $origin $checkedOutHead -- 2>$null)
if ($LASTEXITCODE -ne 0) {
    Write-BeygramHandoffRejection 'SOURCE_DIFF_UNAVAILABLE'
    return
}
if (@($changed | Where-Object { $_ -cnotin $allowed }).Count -ne 0) {
    Write-BeygramHandoffRejection 'SOURCE_DIFF_NOT_ALLOWLISTED'
    return
}
$currentBuild = git rev-parse 'HEAD:beygram/build/build-windows.ps1' 2>$null
if ($LASTEXITCODE -ne 0 -or $currentBuild -cne '1e250b976f8f952fad828a8d39321d615f7a1894') {
    Write-BeygramHandoffRejection 'BUILD_SCRIPT_PIN_MISMATCH'
    return
}

# Require byte-equivalent production -PrepareOnly execution.
$build = 'beygram/build/build-windows.ps1'
$beforeLines = @(git show ('{0}:{1}' -f $origin, $build) 2>$null)
if ($LASTEXITCODE -ne 0) {
    Write-BeygramHandoffRejection 'PREPARE_BLOCK_UNAVAILABLE'
    return
}
$afterLines = @(git show ('HEAD:{0}' -f $build) 2>$null)
if ($LASTEXITCODE -ne 0) {
    Write-BeygramHandoffRejection 'PREPARE_BLOCK_UNAVAILABLE'
    return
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
    $afterEnd -le $afterBlock -or
    $before.Substring($beforeBlock, $beforeEnd - $beforeBlock) -cne $after.Substring($afterBlock, $afterEnd - $afterBlock)) {
    Write-BeygramHandoffRejection 'PREPARE_BLOCK_MISMATCH'
    return
}

"key=$key" >> $env:GITHUB_OUTPUT
"sha256=$digest" >> $env:GITHUB_OUTPUT
Write-Host "Eligible for verified DEV dependency reuse from $origin."
