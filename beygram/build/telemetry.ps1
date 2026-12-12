# Bounded, secret-free build telemetry for hosted Windows builds.
#
# This helper only observes the build. It never changes a command's exit
# status and it must never contain API credentials or user data.

function Get-BeygramResourceSnapshot {
    param(
        [Parameter(Mandatory = $true)][string]$Phase,
        [string]$Path = ''
    )

    $freeDiskMb = $null
    $freeMemoryMb = $null
    $totalMemoryMb = $null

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
            -Property FreePhysicalMemory,TotalVisibleMemorySize -ErrorAction Stop
        $freeMemoryMb = [math]::Round([double]$os.FreePhysicalMemory / 1024, 0)
        $totalMemoryMb = [math]::Round([double]$os.TotalVisibleMemorySize / 1024, 0)
    } catch {
    }

    [ordered]@{
        timestamp = [DateTime]::UtcNow.ToString('o')
        phase = $Phase
        free_disk_mb = $freeDiskMb
        free_memory_mb = $freeMemoryMb
        total_memory_mb = $totalMemoryMb
    }
}

function Write-BeygramTelemetry {
    param(
        [Parameter(Mandatory = $true)][string]$Path,
        [Parameter(Mandatory = $true)][string]$Phase
    )

    try {
        $entry = Get-BeygramResourceSnapshot -Phase $Phase -Path $Path
        $json = $entry | ConvertTo-Json -Compress
        $directory = Split-Path -Parent $Path
        if ($directory -and -not (Test-Path -LiteralPath $directory)) {
            New-Item -ItemType Directory -Force -Path $directory | Out-Null
        }
        $utf8 = [Text.UTF8Encoding]::new($false)
        [IO.File]::AppendAllText($Path, $json + [Environment]::NewLine, $utf8)
        Write-Host "TELEMETRY $json"
    } catch {
        Write-Warning "BeyGram telemetry failed at ${Phase}: $($_.Exception.Message)"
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
