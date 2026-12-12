# Focused Windows fixture for the hosted build's line filter and telemetry contract.
$ErrorActionPreference = 'Stop'

. (Join-Path (Split-Path -Parent $PSScriptRoot) 'telemetry.ps1')

function Assert-BeygramTrue {
    param(
        [bool]$Condition,
        [string]$Message
    )
    if (-not $Condition) {
        throw $Message
    }
}

$cases = @(
    @{ Name = 'nonfatal LNK4099'; Line = 'codegen.obj : warning LNK4099: PDB "x.pdb" was not found'; Expected = $null },
    @{ Name = 'LNK4099 error'; Line = 'codegen.obj : error LNK4099: unexpected'; Expected = 'codegen.obj : error LNK4099: unexpected' },
    @{ Name = 'LNK4099 fatal'; Line = 'codegen.obj : fatal error LNK4099: unexpected'; Expected = 'codegen.obj : fatal error LNK4099: unexpected' },
    @{ Name = 'LNK4099 failed'; Line = 'codegen.obj : warning LNK4099: link failed'; Expected = 'codegen.obj : warning LNK4099: link failed' },
    @{ Name = 'normal line'; Line = 'codegen.cpp'; Expected = 'codegen.cpp' },
    @{ Name = 'overlong line'; Line = ('x' * 5000); Expected = (('x' * 4096) + ' [truncated]') }
)

foreach ($case in $cases) {
    $actual = ConvertTo-BeygramBuildLine -Line $case.Line
    if ($null -eq $case.Expected) {
        if ($null -ne $actual) { throw "Unexpected output for $($case.Name): $actual" }
    } elseif ($actual -cne $case.Expected) {
        throw "Unexpected output for $($case.Name)"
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
} finally {
    if ([IO.Directory]::Exists($root)) {
        [IO.Directory]::Delete($root, $true)
    }
}

Write-Host 'BeyGram build line filter and telemetry contract fixture passed.'
