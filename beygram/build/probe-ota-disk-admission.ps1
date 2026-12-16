# Bounded, read-only drive admission for PR OTA verification. Never moves,
# resizes or creates pagefiles, and never prints pagefile paths or labels.
[CmdletBinding()]
param([switch]$EvidenceOnly)

$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -cne 'true' -or $env:GITHUB_EVENT_NAME -cne 'pull_request' -or
        $env:GITHUB_JOB -cne 'ota-acceptance' -or -not $IsWindows -or
        -not [Environment]::Is64BitProcess -or
        [Runtime.InteropServices.RuntimeInformation]::OSArchitecture -ne [Runtime.InteropServices.Architecture]::X64) {
    throw 'Windows OTA disk admission refused outside the disposable exact PR job.'
}
$helper = Join-Path $PSScriptRoot 'probe-commit-headroom.ps1'
. $helper
if (-not (Test-BeygramPagefileActivationContext -Repository ([string]$env:BEYGRAM_PAGEFILE_REPOSITORY) `
        -EventName ([string]$env:BEYGRAM_PAGEFILE_EVENT_NAME) -RefName ([string]$env:BEYGRAM_PAGEFILE_REF_NAME) `
        -BaseRef ([string]$env:BEYGRAM_PAGEFILE_BASE_REF) -HeadRepository ([string]$env:BEYGRAM_PAGEFILE_HEAD_REPO) `
        -RunnerOS ([string]$env:BEYGRAM_PAGEFILE_RUNNER_OS) -RunnerArch ([string]$env:BEYGRAM_PAGEFILE_RUNNER_ARCH) `
        -RunnerEnvironment ([string]$env:BEYGRAM_PAGEFILE_RUNNER_ENV) -IsWindowsPlatform $true -IsX64Process $true)) {
    throw 'Windows OTA disk admission denied by the existing hosted context guard.'
}
try { $pagefiles = @(Get-BeygramActivePagefiles) }
catch { throw 'PAGEFILE_METADATA_UNAVAILABLE' }

$active = @{}
$unmapped = 0
foreach ($pagefile in $pagefiles) {
    $root = Get-BeygramPagefileRootKey -Path $pagefile.Name
    if ($root -cnotmatch '^[A-Z]:$') { $unmapped++; continue }
    if (-not $active.ContainsKey($root)) { $active[$root] = 0 }
    ++$active[$root]
}
try { $drives = @([IO.DriveInfo]::GetDrives()) }
catch { throw 'FIXED_DRIVE_METADATA_UNAVAILABLE' }

$byRoot = @{}
foreach ($drive in $drives) {
    $root = Get-BeygramPagefileRootKey -Path $drive.Name
    if ($root -cmatch '^[A-Z]:$') { $byRoot[$root] = $drive }
}
$required = [long](32GB + $script:BeygramSpikeReserveBytes)
$system = Get-BeygramPagefileRootKey -Path ([string]$env:SystemDrive)
$roots = @('C:', 'D:') + @($byRoot.Keys) + @($active.Keys)
$volumes = @(
    foreach ($root in ($roots | Sort-Object -Unique)) {
        $entry = [ordered]@{
            root = $root; decision = 'ABSENT'; fixed = $null; ready = $null
            filesystem = $null; total_bytes = $null; effective_free_bytes = $null
            active_pagefiles = 0; os_system_drive = ($root -ceq $system)
            partition_boot = $null; partition_system = $null
        }
        if ($active.ContainsKey($root)) { $entry.active_pagefiles = [int]$active[$root] }
        if ($byRoot.ContainsKey($root)) {
            try {
                $drive = $byRoot[$root]
                $entry.fixed = $drive.DriveType -eq [IO.DriveType]::Fixed
                $entry.ready = $drive.IsReady
                if (-not $entry.fixed) { $entry.decision = 'NOT_FIXED' }
                elseif (-not $entry.ready) { $entry.decision = 'NOT_READY' }
                else {
                    $entry.filesystem = ConvertTo-BeygramFilesystemCode -DriveFormat $drive.DriveFormat
                    $entry.total_bytes = [long]$drive.TotalSize
                    $entry.effective_free_bytes = Get-BeygramEffectiveVolumeFreeBytes -Volume $drive
                    if (-not $entry.filesystem) { $entry.decision = 'FILESYSTEM_UNSUPPORTED' }
                    elseif ($null -eq $entry.effective_free_bytes) { $entry.decision = 'SPACE_UNAVAILABLE' }
                    elseif ($entry.active_pagefiles -gt 0) { $entry.decision = 'ACTIVE_PAGEFILE' }
                    elseif ($entry.effective_free_bytes -lt $required) { $entry.decision = 'INSUFFICIENT_FREE' }
                    else { $entry.decision = 'ELIGIBLE' }
                }
            } catch { $entry.decision = 'DRIVE_METADATA_UNAVAILABLE' }
            try {
                $partition = @(Get-Partition -DriveLetter $root.Substring(0, 1) -ErrorAction Stop)
                if ($partition.Count -eq 1) {
                    $entry.partition_boot = [bool]$partition[0].IsBoot
                    $entry.partition_system = [bool]$partition[0].IsSystem
                }
            } catch { }
        }
        $entry
    }
)
$proof = [ordered]@{
    schema = 1; stage = $(if ($EvidenceOnly) { 'activation_failed' } else { 'before_restore' })
    requested_bytes = [long](32GB); reserve_bytes = [long]$script:BeygramSpikeReserveBytes
    active_pagefiles = [int]$pagefiles.Count; unmapped_pagefiles = [int]$unmapped
    volumes = $volumes
}
Write-Host ('BEYGRAM_OTA_DISK_ADMISSION ' + ($proof | ConvertTo-Json -Compress -Depth 4))
if ($EvidenceOnly) { return }

# Evaluate the real disk rules and get a read-only receipt. Native reserves,
# existing pagefiles and both pre/post conditions are still checked again by
# the unmodified activation step after dependencies are restored.
if ($unmapped -ne 0) { throw 'PAGEFILE_ROOT_UNAVAILABLE' }
$pwsh = (Get-Process -Id $PID).Path
& $pwsh -NoProfile -NonInteractive -File $helper -SizeGiB 32 -DryRun
if ($LASTEXITCODE -ne 0) { throw 'This hosted runner has no verified disk admission for the OTA build.' }
