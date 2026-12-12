# A one-time warm handoff for the first DEV build. Provenance:
# run 48813653357 attempt 1 (push on DEV), prepare 150083408061 succeeded;
# receiving job 150153919169 successfully restored and verified this digest.
$ErrorActionPreference = 'Stop'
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
$changed = @(git diff --name-only $origin HEAD -- 2>$null)
$sourceDiff = $LASTEXITCODE -eq 0 -and @($changed | Where-Object { $_ -cnotin $allowed }).Count -eq 0
$currentBuild = git rev-parse 'HEAD:beygram/build/build-windows.ps1'
$ok = $sourceDiff -and $LASTEXITCODE -eq 0 -and $currentBuild -ceq '1e250b976f8f952fad828a8d39321d615f7a1894'
if ($ok) {
    # Even though the shared script adds the widget test, require that all of
    # the production -PrepareOnly execution itself is still byte-equivalent.
    $build = 'beygram/build/build-windows.ps1'
    $before = [string]::Join([Environment]::NewLine, @(git show ('{0}:{1}' -f $origin, $build)))
    $after = [string]::Join([Environment]::NewLine, @(git show ('HEAD:{0}' -f $build)))
    $start = '$vswhere ='
    $end = 'if ($PrepareOnly) { return }'
    $beforeBlock = $before.IndexOf($start)
    $afterBlock = $after.IndexOf($start)
    $beforeEnd = $before.IndexOf($end)
    $afterEnd = $after.IndexOf($end)
    $ok = $beforeBlock -ge 0 -and $afterBlock -ge 0 -and $beforeEnd -gt $beforeBlock -and
          $afterEnd -gt $afterBlock -and
          $before.Substring($beforeBlock, $beforeEnd - $beforeBlock) -ceq $after.Substring($afterBlock, $afterEnd - $afterBlock)
}
if ($ok) {
    "key=$key" >> $env:GITHUB_OUTPUT
    "sha256=$digest" >> $env:GITHUB_OUTPUT
    Write-Host "Eligible for verified DEV dependency reuse from $origin."
} else {
    Write-Host 'Inputs not proven identical: use the ordinary dependency preparation.'
}
