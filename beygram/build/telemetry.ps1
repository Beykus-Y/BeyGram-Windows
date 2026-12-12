# Bounded, secret-free build telemetry for hosted Windows builds.
#
# The exported file is a single JSONL stream with a fixed schema: an allowlisted
# phase name, a UTC timestamp, elapsed time, and numeric resource/counter fields.
# It never contains build output, paths, environment variables or arguments.
# Telemetry is best-effort: helper failures must never change a build's exit
# status.

$script:BeygramTelemetrySchemaVersion = 1
$script:BeygramTelemetryPhases = @(
    'script:start',
    'source:ready',
    'configure:start',
    'configure:done',
    'configure:failed',
    'widget:start',
    'widget:done',
    'widget:failed',
    'compile:start',
    'compile:progress',
    'compile:done',
    'compile:failed',
    'package:start',
    'package:skipped',
    'package:portable-done',
    'build:done'
)
$script:BeygramTelemetryCounters = @('output_lines', 'suppressed_lines', 'truncated_lines')

function Get-BeygramTelemetryPhases {
    return @($script:BeygramTelemetryPhases)
}

function Get-BeygramResourceSnapshot {
    param(
        [string]$Path = ''
    )

    $freeDiskMb = $null
    $freeMemoryMb = $null
    $totalMemoryMb = $null
    $commitLimitMb = $null
    $committedMb = $null
    $commitHeadroomMb = $null

    try {
        $root = if ($Path) {
            [IO.Path]::GetPathRoot([IO.Path]::GetFullPath($Path))
        } else {
            [IO.Path]::GetPathRoot((Get-Location).ProviderPath)
        }
        if ($root) {
            $drive = [IO.DriveInfo]::new($root)
            $freeDiskMb = [math]::Round($drive.AvailableFreeSpace / 1MB, 0)
        }
    } catch {
    }

    try {
        $os = Get-CimInstance -ClassName Win32_OperatingSystem `
            -Property FreePhysicalMemory, TotalVisibleMemorySize, FreeVirtualMemory, TotalVirtualMemorySize `
            -ErrorAction Stop
        $freeMemoryMb = [math]::Round([double]$os.FreePhysicalMemory / 1024, 0)
        $totalMemoryMb = [math]::Round([double]$os.TotalVisibleMemorySize / 1024, 0)
        if ($null -ne $os.FreeVirtualMemory) {
            $commitHeadroomMb = [math]::Round([double]$os.FreeVirtualMemory / 1024, 0)
        }
        if ($null -ne $os.TotalVirtualMemorySize) {
            $commitLimitMb = [math]::Round([double]$os.TotalVirtualMemorySize / 1024, 0)
        }
    } catch {
    }

    try {
        $memory = Get-CimInstance -ClassName Win32_PerfFormattedData_PerfOS_Memory `
            -Property CommitLimit, CommittedBytes -ErrorAction Stop
        if ($null -ne $memory.CommitLimit -and $null -ne $memory.CommittedBytes) {
            $commitLimitMb = [math]::Round([double]$memory.CommitLimit / 1MB, 0)
            $committedMb = [math]::Round([double]$memory.CommittedBytes / 1MB, 0)
            $commitHeadroomMb = [math]::Max(0, $commitLimitMb - $committedMb)
        }
    } catch {
    }

    return [ordered]@{
        free_disk_mb       = $freeDiskMb
        free_memory_mb     = $freeMemoryMb
        total_memory_mb    = $totalMemoryMb
        commit_limit_mb    = $commitLimitMb
        committed_mb       = $committedMb
        commit_headroom_mb = $commitHeadroomMb
    }
}

function ConvertTo-BeygramCounterValue {
    param(
        [Parameter(Mandatory = $true)][string]$Name,
        $Value
    )

    if ($Value -is [bool]) {
        throw "Telemetry counter is not numeric: $Name"
    }
    $number = 0.0
    if (-not [double]::TryParse([string]$Value, [Globalization.NumberStyles]::Number,
            [Globalization.CultureInfo]::InvariantCulture, [ref]$number)) {
        throw "Telemetry counter is not numeric: $Name"
    }
    if ([double]::IsNaN($number) -or [double]::IsInfinity($number) -or $number -lt 0) {
        throw "Telemetry counter is out of range: $Name"
    }
    return [long][math]::Round($number, 0)
}

function New-BeygramTelemetryEntry {
    param(
        [Parameter(Mandatory = $true)][string]$Phase,
        [datetime]$StartedAt = [DateTime]::UtcNow,
        [hashtable]$Counters = @{}
    )

    if ($script:BeygramTelemetryPhases -cnotcontains $Phase) {
        throw "Telemetry phase is not allowed: $Phase"
    }

    $counterValues = [ordered]@{}
    foreach ($name in $script:BeygramTelemetryCounters) {
        $value = if ($Counters -and $Counters.ContainsKey($name)) { $Counters[$name] } else { 0 }
        $counterValues[$name] = ConvertTo-BeygramCounterValue -Name $name -Value $value
    }

    $now = [DateTime]::UtcNow
    $elapsed = [math]::Round(($now - $StartedAt.ToUniversalTime()).TotalSeconds, 1)
    if ($elapsed -lt 0) {
        $elapsed = 0
    }

    $entry = [ordered]@{
        schema          = [int]$script:BeygramTelemetrySchemaVersion
        timestamp_utc   = $now.ToString('o')
        phase           = $Phase
        elapsed_seconds = $elapsed
    }
    $resources = Get-BeygramResourceSnapshot
    foreach ($key in $resources.Keys) {
        $entry[$key] = $resources[$key]
    }
    foreach ($name in $script:BeygramTelemetryCounters) {
        $entry[$name] = $counterValues[$name]
    }
    return $entry
}

function Write-BeygramTelemetry {
    param(
        [Parameter(Mandatory = $true)][string]$Path,
        [Parameter(Mandatory = $true)][string]$Phase,
        [datetime]$StartedAt = [DateTime]::UtcNow,
        [hashtable]$Counters = @{}
    )

    try {
        $entry = New-BeygramTelemetryEntry -Phase $Phase -StartedAt $StartedAt -Counters $Counters
        $json = $entry | ConvertTo-Json -Compress
        $directory = Split-Path -Parent $Path
        if ($directory -and -not [IO.Directory]::Exists($directory)) {
            [void][IO.Directory]::CreateDirectory($directory)
        }
        $utf8 = [Text.UTF8Encoding]::new($false)
        [IO.File]::AppendAllText($Path, $json + [Environment]::NewLine, $utf8)
        Write-Host "TELEMETRY $json"
    } catch {
        Write-Warning "BeyGram telemetry failed at ${Phase}: $($_.Exception.Message)"
    }
}

function Start-BeygramTelemetrySampler {
    param(
        [Parameter(Mandatory = $true)][string]$TelemetryScript,
        [Parameter(Mandatory = $true)][string]$Path,
        [Parameter(Mandatory = $true)][datetime]$StartedAt,
        [int]$IntervalSeconds = 20
    )

    $jobScript = {
        param($helper, $file, $start, $interval)
        $ErrorActionPreference = 'SilentlyContinue'
        . $helper
        while ($true) {
            Start-Sleep -Seconds $interval
            Write-BeygramTelemetry -Path $file -Phase 'compile:progress' -StartedAt $start
        }
    }
    try {
        if (Get-Command Start-ThreadJob -ErrorAction SilentlyContinue) {
            return Start-ThreadJob -ScriptBlock $jobScript `
                -ArgumentList @($TelemetryScript, $Path, $StartedAt, $IntervalSeconds)
        }
        return Start-Job -ScriptBlock $jobScript `
            -ArgumentList @($TelemetryScript, $Path, $StartedAt, $IntervalSeconds)
    } catch {
        Write-Warning "BeyGram compile telemetry sampler could not start: $($_.Exception.Message)"
        return $null
    }
}

function Stop-BeygramTelemetrySampler {
    param($Job)

    if ($null -eq $Job) {
        return
    }
    try {
        Stop-Job -Job $Job -ErrorAction SilentlyContinue
    } catch {
    }
    try {
        Remove-Job -Job $Job -ErrorAction SilentlyContinue
    } catch {
    }
}

function ConvertTo-BeygramBuildLine {
    param(
        [AllowEmptyString()][string]$Line,
        [int]$MaxLineLength = 4096
    )

    if ($null -eq $Line) {
        return ''
    }
    # LNK4099 is the known nonfatal "PDB not found; linking without debug
    # info" warning. Drop only that warning, never a diagnostic containing an
    # error/fatal marker.
    if ($Line -match '\bLNK4099\b' -and $Line -notmatch '(?i)\b(errors?|fatal|failed)\b') {
        return $null
    }
    if ($MaxLineLength -gt 0 -and $Line.Length -gt $MaxLineLength) {
        return $Line.Substring(0, $MaxLineLength) + ' [truncated]'
    }
    return $Line
}
