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
        Write-Warning 'BeyGram telemetry sample could not be written.'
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
        # A normal background job buffers host output until Receive-Job.
        # Stream to the parent console while the build is still running.
        return Start-ThreadJob -ScriptBlock $jobScript -StreamingHost $Host -ErrorAction Stop `
            -ArgumentList @($TelemetryScript, $Path, $StartedAt, $IntervalSeconds)
    } catch {
        Write-Warning 'BeyGram live compile telemetry sampler could not start.'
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

function ConvertTo-BeygramOtaTestLinkDetail {
    param([string]$Line)

    # Only for the non-distributable OTA test build. Never forward a native
    # line, source/response-file path, demangled message, or referring symbol.
    if ($Line -cmatch '\berror (LNK2001|LNK2019): unresolved external symbol[ \t]+(?:"[^"\r\n]{1,2048}"[ \t]+)?\(((?:__imp_)?(?:\?[A-Za-z0-9_?$@]{1,159}|[A-Za-z_][A-Za-z0-9_]{0,119}))\)(?: referenced in function | \[|$)') {
        return "BEYGRAM_OTA_TEST_LINK_SYMBOL $($Matches[1]) $($Matches[2])"
    }
    if ($Line -cmatch '\berror (LNK2001|LNK2019): unresolved external symbol[ \t]+((?:__imp_)?(?:\?[A-Za-z0-9_?$@]{1,159}|[A-Za-z_][A-Za-z0-9_]{0,119}))(?: referenced in function | \[|$)') {
        return "BEYGRAM_OTA_TEST_LINK_SYMBOL $($Matches[1]) $($Matches[2])"
    }
    if ($Line -cmatch '\berror LNK1120:\s+([1-9][0-9]{0,3}) unresolved externals?\b') {
        return "BEYGRAM_OTA_TEST_LINK_COUNT $($Matches[1])"
    }
}

function ConvertTo-BeygramOtaTestCompileDetail {
    param([string]$Line)
    if ($Line -cnotmatch '\berror C1083\s*:') { return }
    $kind = 'UNCLASSIFIED'
    $leaf = 'UNAVAILABLE'
    if ($Line -cmatch '\berror C1083\s*:\s*Cannot open (include file|source file|compiler generated file|program database file|object file|type library file)\s*:\s*[\x27"]([^\x00-\x1f\x27"]{1,512})[\x27"]') {
        $kind = switch -CaseSensitive ($Matches[1]) {
            'include file' { 'INCLUDE' }
            'source file' { 'SOURCE' }
            'compiler generated file' { 'OUTPUT' }
            'program database file' { 'PDB' }
            'object file' { 'OBJECT' }
            'type library file' { 'TYPE_LIBRARY' }
        }
        $name = ($Matches[2] -split '[\\/]')[-1]
        if ($name -cmatch '^[A-Za-z0-9_][A-Za-z0-9_.-]{0,60}\.(?:h|hh|hpp|hxx|inc|inl|ipp|tcc|tlb|c|cc|cpp|cxx|obj|pdb|pch|ifc|lib)$' -and
                -not $name.Contains('..')) {
            $leaf = $name
        }
    }
    return "BEYGRAM_OTA_TEST_COMPILE_DETAIL C1083 $kind $leaf"
}

function Invoke-BeygramRestrictedCommand {
    param(
        [Parameter(Mandatory = $true)][string]$BatchPath,
        [switch]$OtaTestLinkDetail,
        [switch]$OtaTestCompileDetail
    )

    # Do not publish native text, even after replacing known secret literals.
    # A finite set of compiler/runner diagnostics is useful without echoing
    # paths, response-file contents, command lines or compiler messages.
    $PSNativeCommandUseErrorActionPreference = $false
    $state = @{ OutputLines = 0; Seen = @{}; TestLinkSymbols = @{}; TestLinkCount = $false; TestCompileDetails = @{} }
    & cmd.exe /d /c $BatchPath 2>&1 | ForEach-Object {
        $state.OutputLines++
        if ($OtaTestCompileDetail -and $state.TestCompileDetails.Count -lt 3) {
            $compileDetail = ConvertTo-BeygramOtaTestCompileDetail -Line ([string]$_)
            if ($compileDetail -and -not $state.TestCompileDetails.ContainsKey($compileDetail)) {
                $state.TestCompileDetails[$compileDetail] = $true
                Write-Host $compileDetail
            }
        }
        if ($OtaTestLinkDetail -and ($state.TestLinkSymbols.Count -lt 4 -or -not $state.TestLinkCount)) {
            $detail = ConvertTo-BeygramOtaTestLinkDetail -Line ([string]$_)
            if ($detail -clike 'BEYGRAM_OTA_TEST_LINK_SYMBOL *' -and $state.TestLinkSymbols.Count -lt 4 -and
                    -not $state.TestLinkSymbols.ContainsKey($detail)) {
                $state.TestLinkSymbols[$detail] = $true
                Write-Host $detail
            } elseif ($detail -clike 'BEYGRAM_OTA_TEST_LINK_COUNT *' -and -not $state.TestLinkCount) {
                $state.TestLinkCount = $true
                Write-Host $detail
            }
        }
        if ([string]$_ -match '(?i)\b(?:fatal )?error\s+(C1060|C1076|C3859|C1083|LNK1102|LNK1120|LNK1181|LNK2001|LNK2019|MSB6006|MSB8066)\s*:') {
            $code = $Matches[1].ToUpperInvariant()
            if (-not $state.Seen.ContainsKey($code)) {
                $state.Seen[$code] = $true
                Write-Host "BEYGRAM_BUILD_ERROR_CODE $code"
            }
        }
    }
    $exitCode = $LASTEXITCODE
    return @{ ExitCode = $exitCode; OutputLines = $state.OutputLines }
}
