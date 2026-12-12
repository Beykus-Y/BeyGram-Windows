# Focused Windows fixture for the hosted build's log filter and telemetry.
$ErrorActionPreference = 'Stop'

. (Join-Path (Split-Path -Parent $PSScriptRoot) 'telemetry.ps1')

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

$root = Join-Path ([IO.Path]::GetTempPath()) ('beygram-telemetry-' + [guid]::NewGuid().ToString('N'))
try {
    $path = Join-Path $root 'nested\phases.jsonl'
    Write-BeygramTelemetry -Path $path -Phase 'fixture:start'
    Write-BeygramTelemetry -Path $path -Phase 'fixture:done'
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) {
        throw 'Telemetry file was not created.'
    }
    $lines = @(Get-Content -LiteralPath $path)
    if ($lines.Count -ne 2) {
        throw "Unexpected telemetry line count: $($lines.Count)"
    }
    $entry = $lines[0] | ConvertFrom-Json
    if ($entry.phase -cne 'fixture:start' -or -not $entry.timestamp) {
        throw 'Telemetry phase/timestamp is missing.'
    }
    foreach ($field in @('free_disk_mb', 'free_memory_mb', 'total_memory_mb')) {
        if ($entry.PSObject.Properties.Name -notcontains $field) {
            throw "Telemetry field is missing: $field"
        }
    }
} finally {
    Remove-Item -LiteralPath $root -Recurse -Force -ErrorAction SilentlyContinue
}

Write-Host 'BeyGram build log filter and telemetry fixture passed.'
