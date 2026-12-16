# Focused Windows fixture for hosted build diagnostics and live telemetry.
$ErrorActionPreference = 'Stop'

$helper = Join-Path (Split-Path -Parent $PSScriptRoot) 'telemetry.ps1'
. $helper

function Assert-BeygramTrue {
    param(
        [bool]$Condition,
        [string]$Message
    )
    if (-not $Condition) {
        throw $Message
    }
}

# Contract: fixed schema, allowlisted phases, numeric counters only, no paths.
$expectedFields = @(
    'schema',
    'timestamp_utc',
    'phase',
    'elapsed_seconds',
    'free_disk_mb',
    'free_memory_mb',
    'total_memory_mb',
    'commit_limit_mb',
    'committed_mb',
    'commit_headroom_mb',
    'output_lines',
    'suppressed_lines',
    'truncated_lines'
)
$phases = @(Get-BeygramTelemetryPhases)
foreach ($phase in @('script:start', 'source:ready', 'configure:start', 'widget:start',
        'compile:start', 'compile:progress', 'compile:done', 'package:skipped', 'build:done')) {
    Assert-BeygramTrue ($phases -ccontains $phase) "Allowed telemetry phase is missing: $phase"
}

$entry = New-BeygramTelemetryEntry -Phase 'compile:progress' `
    -StartedAt ([DateTime]::UtcNow.AddSeconds(-5)) `
    -Counters @{ output_lines = 12; suppressed_lines = 1; truncated_lines = 2; unexpected_field = 'C:\secret' }
$actualFields = @($entry.Keys)
Assert-BeygramTrue ($actualFields.Count -eq $expectedFields.Count) 'Telemetry schema field count changed.'
foreach ($field in $expectedFields) {
    Assert-BeygramTrue ($actualFields -ccontains $field) "Telemetry schema field is missing: $field"
}
foreach ($field in $actualFields) {
    Assert-BeygramTrue ($expectedFields -ccontains $field) "Unexpected telemetry schema field: $field"
}
Assert-BeygramTrue ($entry.schema -eq 1) 'Telemetry schema version is not 1.'
Assert-BeygramTrue ($entry.phase -ceq 'compile:progress') 'Telemetry phase changed.'
Assert-BeygramTrue ($entry.elapsed_seconds -ge 0) 'Telemetry elapsed time is negative.'
Assert-BeygramTrue ($entry.output_lines -eq 12) 'Telemetry output counter is wrong.'
Assert-BeygramTrue ($entry.suppressed_lines -eq 1) 'Telemetry suppressed counter is wrong.'
Assert-BeygramTrue ($entry.truncated_lines -eq 2) 'Telemetry truncated counter is wrong.'

foreach ($field in @('schema', 'elapsed_seconds', 'free_disk_mb', 'free_memory_mb',
        'total_memory_mb', 'commit_limit_mb', 'committed_mb', 'commit_headroom_mb',
        'output_lines', 'suppressed_lines', 'truncated_lines')) {
    $value = $entry[$field]
    if ($null -ne $value) {
        Assert-BeygramTrue (($value -is [int]) -or ($value -is [long]) -or
            ($value -is [double]) -or ($value -is [decimal])) "Telemetry field is not numeric: $field"
    }
}

$json = $entry | ConvertTo-Json -Compress
Assert-BeygramTrue ($json -cnotmatch '[A-Za-z]:\\') 'Telemetry contains an absolute path.'
if ($env:GITHUB_WORKSPACE) {
    Assert-BeygramTrue ($json -cnotmatch [regex]::Escape($env:GITHUB_WORKSPACE)) 'Telemetry contains the workspace path.'
}

$threw = $false
try {
    [void](New-BeygramTelemetryEntry -Phase 'compile:progress C:\secret')
} catch {
    $threw = $true
}
Assert-BeygramTrue $threw 'Telemetry accepted a non-allowlisted phase.'

$threw = $false
try {
    [void](New-BeygramTelemetryEntry -Phase 'compile:progress' -Counters @{ output_lines = 'C:\secret' })
} catch {
    $threw = $true
}
Assert-BeygramTrue $threw 'Telemetry accepted a non-numeric counter.'

$root = Join-Path ([IO.Path]::GetTempPath()) ('beygram-telemetry-' + [guid]::NewGuid().ToString('N'))
try {
    [void][IO.Directory]::CreateDirectory($root)
    $batch = Join-Path $root 'test.cmd'
    @('@echo off', 'echo fake_sensitive_value', 'echo source.cpp : fatal error C1060: fake_sensitive_value 1>&2',
        'echo source.cpp : fatal error C1060: another_sensitive_value',
        'echo source.cpp : error Z9541: fake_sensitive_value', 'exit /b 17') |
        Set-Content -LiteralPath $batch -Encoding ascii
    $records = @(Invoke-BeygramRestrictedCommand -BatchPath $batch 6>&1)
    $result = $records[-1]
    Assert-BeygramTrue ($result.ExitCode -eq 17) 'The restricted wrapper lost the native nonzero exit code.'
    Assert-BeygramTrue ($result.OutputLines -eq 4) 'The restricted wrapper lost native output lines.'
    $diagnostics = @($records | Where-Object { $_ -is [System.Management.Automation.InformationRecord] })
    Assert-BeygramTrue ($diagnostics.Count -eq 1 -and [string]$diagnostics[0] -ceq 'BEYGRAM_BUILD_ERROR_CODE C1060') `
        'Only one fixed allowlisted diagnostic may be emitted.'

    # Real linker output shape, synthetic values. Show canonical symbol names
    # only when explicitly requested, and never leak a path or context string.
    $undecorated = ConvertTo-BeygramOtaTestLinkDetail -Line 'app.obj : error LNK2001: unresolved external symbol __imp_OtaFixtureImport [ignored.vcxproj]'
    Assert-BeygramTrue ($undecorated -ceq 'BEYGRAM_OTA_TEST_LINK_SYMBOL LNK2001 __imp_OtaFixtureImport') `
        'A canonical C import or LNK2001 failed to parse.'
    $import = ConvertTo-BeygramOtaTestLinkDetail -Line 'app.obj : error LNK2019: unresolved external symbol __imp_DnsQuery_W referenced in function "opaque" (?query@QDnsLookupRunnable@@AEAAXPEAVQDnsLookupReply@@@Z) [ignored.vcxproj]'
    Assert-BeygramTrue ($import -ceq 'BEYGRAM_OTA_TEST_LINK_SYMBOL LNK2019 __imp_DnsQuery_W') `
        'The referring C++ function must not replace the unresolved DNS import.'
    $missingInclude = ConvertTo-BeygramOtaTestCompileDetail -Line "source.cpp(1): fatal error C1083: Cannot open include file: 'D:\sensitive\generated\scheme.h': No such file or directory [other-sensitive.vcxproj]"
    Assert-BeygramTrue ($missingInclude -ceq 'BEYGRAM_OTA_TEST_COMPILE_DETAIL C1083 INCLUDE scheme.h') 'The test-only C1083 record leaked a path or missed the leaf.'
    $unsafeLeaf = ConvertTo-BeygramOtaTestCompileDetail -Line "source.cpp(1): fatal error C1083: Cannot open compiler generated file: 'C:\sensitive\not a safe name.obj': No space left"
    Assert-BeygramTrue ($unsafeLeaf -ceq 'BEYGRAM_OTA_TEST_COMPILE_DETAIL C1083 OUTPUT UNAVAILABLE') 'The test-only C1083 record accepted an unsafe name.'
    $unrelated = ConvertTo-BeygramOtaTestCompileDetail -Line "source.cpp(1): fatal error C1060: anything private"
    Assert-BeygramTrue ($null -eq $unrelated) 'Test-only C1083 reporting forwarded an unrelated diagnostic.'

    $linkBatch = Join-Path $root 'link-error.cmd'
    @('@echo off',
        'echo C:\fake_sensitive_path\source.obj : error LNK2019: unresolved external symbol "opaque fake_sensitive_value" ^(?OtaFixtureSymbol@@YAXXZ^) referenced in function fake_sensitive_caller [C:\fake_sensitive_path\app.vcxproj] 1>&2',
        'echo C:\fake_sensitive_path\app.exe : fatal error LNK1120: 1 unresolved externals',
        'echo error LNK2019: unrelated fake_sensitive_value', 'exit /b 19') |
        Set-Content -LiteralPath $linkBatch -Encoding ascii
    $productionRecords = @(Invoke-BeygramRestrictedCommand -BatchPath $linkBatch 6>&1)
    Assert-BeygramTrue (@($productionRecords | Where-Object { [string]$_ -clike 'BEYGRAM_OTA_TEST_LINK_*' }).Count -eq 0) `
        'Production-style diagnostics reported a link symbol.'
    $otaRecords = @(Invoke-BeygramRestrictedCommand -BatchPath $linkBatch -OtaTestLinkDetail 6>&1)
    $otaDiagnostics = @($otaRecords | Where-Object { $_ -is [System.Management.Automation.InformationRecord] } | ForEach-Object { [string]$_ })
    Assert-BeygramTrue ($otaRecords[-1].ExitCode -eq 19 -and $otaRecords[-1].OutputLines -eq 3) `
        'The isolated linker failure lost the exit code or native output count.'
    Assert-BeygramTrue ($otaDiagnostics -ccontains 'BEYGRAM_OTA_TEST_LINK_SYMBOL LNK2019 ?OtaFixtureSymbol@@YAXXZ' -and
        $otaDiagnostics -ccontains 'BEYGRAM_OTA_TEST_LINK_COUNT 1' -and $otaDiagnostics.Count -eq 4) `
        'Expected exactly the fixed error codes and the isolated linker evidence.'
    Assert-BeygramTrue (($otaDiagnostics -join "`n") -cnotmatch 'fake_sensitive|[A-Za-z]:\\') `
        'The isolated diagnostics leaked input text or a file path.'

    $path = Join-Path (Join-Path $root 'nested') 'phases.jsonl'
    Write-BeygramTelemetry -Path $path -Phase 'script:start'
    Write-BeygramTelemetry -Path $path -Phase 'source:ready'
    Write-BeygramTelemetry -Path $path -Phase 'not:an:allowed:phase'
    if (-not [IO.File]::Exists($path)) {
        throw 'Telemetry file was not created.'
    }
    $lines = @([IO.File]::ReadAllLines($path))
    if ($lines.Count -ne 2) {
        throw "Unexpected telemetry line count: $($lines.Count)"
    }
    $first = $lines[0] | ConvertFrom-Json
    $second = $lines[1] | ConvertFrom-Json
    if ($first.phase -cne 'script:start' -or $second.phase -cne 'source:ready' -or -not $first.timestamp_utc) {
        throw 'Telemetry phase/timestamp is missing.'
    }
    $telemetryText = [IO.File]::ReadAllText($path)
    if ($telemetryText -cmatch '[A-Za-z]:\\') {
        throw 'Telemetry file contains an absolute path.'
    }

    # Demand a live host line while the child is still blocked in a native
    # pipeline; reading the JSONL or waiting for the job is not sufficient.
    $livePath = Join-Path $root 'live.jsonl'
    $childScript = Join-Path $root 'live.ps1'
    @'
param($Helper, $TelemetryPath)
$ErrorActionPreference = 'Stop'
. $Helper
$job = Start-BeygramTelemetrySampler -TelemetryScript $Helper -Path $TelemetryPath -StartedAt ([DateTime]::UtcNow) -IntervalSeconds 1
try {
    & (Join-Path $PSHOME 'pwsh.exe') -NoProfile -Command 'Start-Sleep -Seconds 45' 2>&1 | Out-Null
} finally {
    Stop-BeygramTelemetrySampler $job
}
'@ | Set-Content -LiteralPath $childScript -Encoding utf8NoBOM
    $info = [Diagnostics.ProcessStartInfo]::new((Join-Path $PSHOME 'pwsh.exe'))
    $info.UseShellExecute = $false
    $info.RedirectStandardOutput = $true
    foreach ($arg in @('-NoProfile', '-NonInteractive', '-File', $childScript, $helper, $livePath)) {
        $info.ArgumentList.Add($arg)
    }
    $child = [Diagnostics.Process]::Start($info)
    try {
        $line = $child.StandardOutput.ReadLineAsync()
        Assert-BeygramTrue ($line.Wait(30000) -and -not $child.HasExited) 'Sampler did not emit while the native command was still running.'
        Assert-BeygramTrue ($null -ne $line.Result -and $line.Result.StartsWith('TELEMETRY ')) 'Sampler did not emit a fixed telemetry line.'
        $liveEntry = $line.Result.Substring(10) | ConvertFrom-Json
        Assert-BeygramTrue ($liveEntry.phase -ceq 'compile:progress') 'Wrong live sample phase.'
        Assert-BeygramTrue ([IO.File]::Exists($livePath)) 'Live sample missing from JSONL file.'
    } finally {
        if (-not $child.HasExited) { $child.Kill($true) }
        $child.WaitForExit()
        $child.Dispose()
    }
} finally {
    if ([IO.Directory]::Exists($root)) {
        [IO.Directory]::Delete($root, $true)
    }
}

Write-Host 'BeyGram restricted diagnostics and live telemetry fixture passed.'
# The deliberate native failure has already been asserted above. Do not let
# its LASTEXITCODE escape this standalone CI fixture after successful cleanup.
exit 0
