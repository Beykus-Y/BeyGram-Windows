# Focused fixture for the commit-headroom activation decision logic.
# Runs on any PowerShell host (including Linux): it dot-sources the helper,
# which must not execute the activation when dot-sourced, and exercises
# only the pure validation helpers. No Windows pagefile is created here.
$ErrorActionPreference = 'Stop'

$helper = Join-Path (Split-Path -Parent $PSScriptRoot) 'probe-commit-headroom.ps1'
. $helper

function Assert-BeygramSpikeTrue {
    param(
        [bool]$Condition,
        [string]$Message
    )
    if (-not $Condition) {
        throw $Message
    }
}

$GiB = [long](1GB)
$MiB = [long](1MB)
$reserve = [long](10GB)

# Fixed sizing: exactly 32 GiB is accepted, anything else is rejected.
Assert-BeygramSpikeTrue (-not (Test-BeygramSpikeSizeGiB -SizeGiB 7)) 'Size below the fixed spike size was accepted.'
Assert-BeygramSpikeTrue (-not (Test-BeygramSpikeSizeGiB -SizeGiB 8)) 'Size 8 GiB was accepted for the fixed 32 GiB spike.'
Assert-BeygramSpikeTrue (-not (Test-BeygramSpikeSizeGiB -SizeGiB 16)) 'Size 16 GiB was accepted for the fixed 32 GiB spike.'
Assert-BeygramSpikeTrue (-not (Test-BeygramSpikeSizeGiB -SizeGiB 31)) 'Size 31 GiB was accepted for the fixed 32 GiB spike.'
Assert-BeygramSpikeTrue (Test-BeygramSpikeSizeGiB -SizeGiB 32) 'Size 32 GiB was rejected.'
Assert-BeygramSpikeTrue (-not (Test-BeygramSpikeSizeGiB -SizeGiB 33)) 'Size above the fixed spike size was accepted.'
Assert-BeygramSpikeTrue ($script:BeygramSpikeMinStartupHeadroomBytes -eq (45 * $GiB)) 'Startup headroom floor is not 45 GiB.'

# Guard context: only the authorized repository on a genuine GitHub-hosted
# Windows X64 runner, for a DEV push or a same-repo PR against DEV.
function Test-BeygramGuard {
    param([hashtable]$Overrides)
    $values = @{
        Repository = 'Beykus-Y/BeyGram-Windows'; EventName = 'push'; RefName = 'DEV'
        BaseRef = ''; HeadRepository = ''; RunnerOS = 'Windows'; RunnerArch = 'X64'
        RunnerEnvironment = 'github-hosted'; IsWindowsPlatform = $true; IsX64Process = $true
    }
    foreach ($key in @($Overrides.Keys)) { $values[$key] = $Overrides[$key] }
    return (Test-BeygramPagefileActivationContext `
        -Repository ([string]$values.Repository) -EventName ([string]$values.EventName) `
        -RefName ([string]$values.RefName) -BaseRef ([string]$values.BaseRef) `
        -HeadRepository ([string]$values.HeadRepository) -RunnerOS ([string]$values.RunnerOS) `
        -RunnerArch ([string]$values.RunnerArch) -RunnerEnvironment ([string]$values.RunnerEnvironment) `
        -IsWindowsPlatform ([bool]$values.IsWindowsPlatform) -IsX64Process ([bool]$values.IsX64Process))
}
Assert-BeygramSpikeTrue (Test-BeygramGuard -Overrides @{}) 'The DEV push guard context was rejected.'
Assert-BeygramSpikeTrue (Test-BeygramGuard -Overrides @{
    EventName = 'workflow_dispatch'; RefName = 'DEV'; BaseRef = ''; HeadRepository = '' }) 'The manual DEV dispatch guard context was rejected.'
Assert-BeygramSpikeTrue (Test-BeygramGuard -Overrides @{
    EventName = 'pull_request'; RefName = '7/merge'; BaseRef = 'DEV'
    HeadRepository = 'Beykus-Y/BeyGram-Windows' }) 'The same-repo PR guard context was rejected.'
Assert-BeygramSpikeTrue (-not (Test-BeygramGuard -Overrides @{ Repository = 'Beykus-Y/other' })) 'A foreign repository was accepted.'
Assert-BeygramSpikeTrue (-not (Test-BeygramGuard -Overrides @{
    EventName = 'workflow_dispatch'; RefName = 'main' })) 'A manual non-DEV ref was accepted.'
Assert-BeygramSpikeTrue (-not (Test-BeygramGuard -Overrides @{
    EventName = 'workflow_dispatch'; RefName = 'DEV'; BaseRef = 'main' })) 'A manual dispatch with an unrelated base ref was accepted.'
Assert-BeygramSpikeTrue (-not (Test-BeygramGuard -Overrides @{ RefName = 'main' })) 'A push to a non-DEV ref was accepted.'
Assert-BeygramSpikeTrue (-not (Test-BeygramGuard -Overrides @{
    EventName = 'pull_request'; BaseRef = 'main'; HeadRepository = 'Beykus-Y/BeyGram-Windows' })) 'A PR against main was accepted.'
Assert-BeygramSpikeTrue (-not (Test-BeygramGuard -Overrides @{
    EventName = 'pull_request'; BaseRef = 'DEV'; HeadRepository = 'someone/fork' })) 'A fork PR was accepted.'
Assert-BeygramSpikeTrue (-not (Test-BeygramGuard -Overrides @{ RunnerEnvironment = 'self-hosted' })) 'A self-hosted runner was accepted.'
Assert-BeygramSpikeTrue (-not (Test-BeygramGuard -Overrides @{ RunnerOS = 'Linux' })) 'A non-Windows runner OS was accepted.'
Assert-BeygramSpikeTrue (-not (Test-BeygramGuard -Overrides @{ RunnerArch = 'ARM64' })) 'A non-x64 runner was accepted.'
Assert-BeygramSpikeTrue (-not (Test-BeygramGuard -Overrides @{ IsWindowsPlatform = $false })) 'A non-Windows platform was accepted.'
Assert-BeygramSpikeTrue (-not (Test-BeygramGuard -Overrides @{ IsX64Process = $false })) 'A non-x64 process was accepted.'
Assert-BeygramSpikeTrue (-not (Test-BeygramGuard -Overrides @{ Repository = '' })) 'A missing repository was accepted.'

# Fixed verified filesystem codes only: NTFS and ReFS (REFS). Anything else,
# including a missing format, maps to no code and is therefore ineligible.
Assert-BeygramSpikeTrue ((ConvertTo-BeygramFilesystemCode -DriveFormat 'NTFS') -ceq 'NTFS') 'NTFS code mapping changed.'
Assert-BeygramSpikeTrue ((ConvertTo-BeygramFilesystemCode -DriveFormat 'ReFS') -ceq 'REFS') 'ReFS code mapping changed.'
Assert-BeygramSpikeTrue ($null -eq (ConvertTo-BeygramFilesystemCode -DriveFormat 'FAT32')) 'FAT32 was given a filesystem code.'
Assert-BeygramSpikeTrue ($null -eq (ConvertTo-BeygramFilesystemCode -DriveFormat 'exFAT')) 'exFAT was given a filesystem code.'
Assert-BeygramSpikeTrue ($null -eq (ConvertTo-BeygramFilesystemCode -DriveFormat '')) 'An empty filesystem format was given a code.'

# Assert the finite stage-to-code contract, not just a character pattern.
# In particular, SIZE_NOT_FIXED_32 intentionally includes digits.
$expectedFailureCodes = [ordered]@{
    guard_context          = 'GUARD_CONTEXT_DENIED'
    size                   = 'SIZE_NOT_FIXED_32'
    accept_switch          = 'ACCEPT_SWITCH_MISSING'
    active_pagefiles_before = 'ACTIVE_PAGEFILES_UNAVAILABLE'
    active_pagefiles_after  = 'ACTIVE_PAGEFILES_UNAVAILABLE'
    disk_before            = 'DISK_SAFETY_FAILED'
    disk_after             = 'DISK_SAFETY_FAILED'
    native_init            = 'NATIVE_INIT_FAILED'
    native_counters_before = 'NATIVE_COUNTERS_FAILED'
    native_counters_after  = 'NATIVE_COUNTERS_FAILED'
    create_pagefile        = 'CREATE_PAGEFILE_FAILED'
    'unknown-stage'        = 'ACTIVATION_FAILED'
    ''                     = 'ACTIVATION_FAILED'
}
foreach ($entry in $expectedFailureCodes.GetEnumerator()) {
    $code = Get-BeygramActivationErrorCode -Stage $entry.Key
    Assert-BeygramSpikeTrue ($code -is [string] -and $code -ceq $entry.Value) `
        "Unexpected activation error code for stage '$($entry.Key)'."
}

# Drive decision: enough free space for size + reserve, no active pagefile
# on the volume, largest free space wins. Only fixed NTFS/ReFS volumes are
# eligible; no volume letter is assumed.
$requested = 32 * $GiB
$decision = Get-BeygramSpikeDriveDecision `
    -Drives @(
        [pscustomobject]@{ Root = 'C:\'; DriveType = 'Fixed'; DriveFormat = 'NTFS'; TotalFreeSpace = 20 * $GiB; AvailableFreeSpace = 20 * $GiB },
        [pscustomobject]@{ Root = 'D:\'; DriveType = 'Fixed'; DriveFormat = 'ReFS'; TotalFreeSpace = 100 * $GiB; AvailableFreeSpace = 100 * $GiB },
        [pscustomobject]@{ Root = 'E:\'; DriveType = 'Fixed'; DriveFormat = 'NTFS'; TotalFreeSpace = 150 * $GiB; AvailableFreeSpace = 150 * $GiB }
    ) `
    -RequestedBytes $requested `
    -ReserveBytes $reserve `
    -ActivePagefiles @('E:\pagefile.sys')
Assert-BeygramSpikeTrue ($null -ne $decision) 'No drive was selected for a valid fixture.'
Assert-BeygramSpikeTrue ($decision.Root -ceq 'D:\') 'The active-pagefile volume or a too-small volume was selected.'
Assert-BeygramSpikeTrue ($decision.FilesystemCode -ceq 'REFS') 'The selected ReFS volume code was not recorded.'
Assert-BeygramSpikeTrue ($decision.RootKey -ceq 'D:') 'The selected volume root key was not recorded.'

# Ineligible drive kinds and filesystem types are never selected.
foreach ($ineligible in @(
        [pscustomobject]@{ Root = 'D:\'; DriveType = 'Removable'; DriveFormat = 'NTFS'; TotalFreeSpace = 100 * $GiB; AvailableFreeSpace = 100 * $GiB },
        [pscustomobject]@{ Root = 'D:\'; DriveType = 'Fixed'; DriveFormat = 'FAT32'; TotalFreeSpace = 100 * $GiB; AvailableFreeSpace = 100 * $GiB },
        [pscustomobject]@{ Root = 'D:\'; DriveType = 'Fixed'; DriveFormat = 'exFAT'; TotalFreeSpace = 100 * $GiB; AvailableFreeSpace = 100 * $GiB },
        [pscustomobject]@{ Root = 'D:\'; TotalFreeSpace = 100 * $GiB; AvailableFreeSpace = 100 * $GiB })) {
    $ineligibleDecision = Get-BeygramSpikeDriveDecision -Drives @($ineligible) `
        -RequestedBytes $requested -ReserveBytes $reserve -ActivePagefiles @()
    Assert-BeygramSpikeTrue ($null -eq $ineligibleDecision) 'An ineligible drive type or filesystem was selected.'
}

# Reserve guard: exactly size + reserve is eligible, one byte less is not.
$exact = Get-BeygramSpikeDriveDecision `
    -Drives @([pscustomobject]@{ Root = 'D:\'; DriveType = 'Fixed'; DriveFormat = 'NTFS'; TotalFreeSpace = ($requested + $reserve); AvailableFreeSpace = ($requested + $reserve) }) `
    -RequestedBytes $requested -ReserveBytes $reserve -ActivePagefiles @()
Assert-BeygramSpikeTrue ($null -ne $exact) 'A volume with exactly size + reserve was rejected.'
$short = Get-BeygramSpikeDriveDecision `
    -Drives @([pscustomobject]@{ Root = 'D:\'; DriveType = 'Fixed'; DriveFormat = 'NTFS'; TotalFreeSpace = ($requested + $reserve - 1); AvailableFreeSpace = ($requested + $reserve - 1) }) `
    -RequestedBytes $requested -ReserveBytes $reserve -ActivePagefiles @()
Assert-BeygramSpikeTrue ($null -eq $short) 'A volume below size + reserve was selected.'

# Both pre-creation selection and post-creation measurement use the same
# conservative minimum. A large physical volume cannot bypass a caller quota.
$quotaVolume = [pscustomobject]@{
    Root = 'D:\'; DriveType = 'Fixed'; DriveFormat = 'ReFS'; TotalFreeSpace = 100 * $GiB; AvailableFreeSpace = ($requested + $reserve - 1)
}
$quotaBlocked = Get-BeygramSpikeDriveDecision -Drives @($quotaVolume) `
    -RequestedBytes $requested -ReserveBytes $reserve -ActivePagefiles @()
Assert-BeygramSpikeTrue ($null -eq $quotaBlocked) 'A volume was selected despite insufficient caller-available space.'
Assert-BeygramSpikeTrue ((Get-BeygramEffectiveVolumeFreeBytes -Volume $quotaVolume) -eq ($requested + $reserve - 1)) 'The smaller caller-available counter did not determine effective space.'
$physicalLower = [pscustomobject]@{ TotalFreeSpace = $reserve; AvailableFreeSpace = 100 * $GiB }
Assert-BeygramSpikeTrue ((Get-BeygramEffectiveVolumeFreeBytes -Volume $physicalLower) -eq $reserve) 'The smaller total-volume counter did not determine effective space.'
$missingTotal = [pscustomobject]@{ AvailableFreeSpace = 100 * $GiB }
$missingAvailable = [pscustomobject]@{ TotalFreeSpace = 100 * $GiB }
Assert-BeygramSpikeTrue ($null -eq (Get-BeygramEffectiveVolumeFreeBytes -Volume $missingTotal)) 'A missing total-volume counter was accepted.'
Assert-BeygramSpikeTrue ($null -eq (Get-BeygramEffectiveVolumeFreeBytes -Volume $missingAvailable)) 'A missing caller-available counter was accepted.'
$postQuota = [pscustomobject]@{ TotalFreeSpace = 100 * $GiB; AvailableFreeSpace = ($reserve - 1) }
$postQuotaFree = Get-BeygramEffectiveVolumeFreeBytes -Volume $postQuota
Assert-BeygramSpikeTrue (-not (Test-BeygramVolumeFreeReserve -FreeBytes $postQuotaFree -ReserveBytes $reserve)) 'The post-creation reserve accepted a caller quota below the floor.'

# An active pagefile on the only eligible volume blocks selection entirely;
# extension mode must never be inferred from this helper.
$blocked = Get-BeygramSpikeDriveDecision `
    -Drives @([pscustomobject]@{ Root = 'D:\'; DriveType = 'Fixed'; DriveFormat = 'ReFS'; TotalFreeSpace = 100 * $GiB; AvailableFreeSpace = 100 * $GiB }) `
    -RequestedBytes $requested -ReserveBytes $reserve `
    -ActivePagefiles @('D:\pagefile.sys')
Assert-BeygramSpikeTrue ($null -eq $blocked) 'A volume with an active pagefile was selected.'

# Volume safety over the calculated paging/workspace/temp/output volumes:
# effective free is the minimum already applied by the caller; the request
# is subtracted once from the paging volume only, every distinct volume
# must keep the reserve, and only NTFS/REFS codes are eligible.
function New-BeygramVolumeSnapshot {
    param([string]$RootKey, [string]$Code, $FreeBytes)
    return [pscustomobject]@{ RootKey = $RootKey; FilesystemCode = $Code; EffectiveFreeBytes = $FreeBytes }
}
$safeVolumes = @(
    (New-BeygramVolumeSnapshot -RootKey 'D:' -Code 'REFS' -FreeBytes (100 * $GiB)),
    (New-BeygramVolumeSnapshot -RootKey 'D:' -Code 'REFS' -FreeBytes (100 * $GiB)),
    (New-BeygramVolumeSnapshot -RootKey 'C:' -Code 'NTFS' -FreeBytes (50 * $GiB)))
Assert-BeygramSpikeTrue (Test-BeygramVolumeSafety -Volumes $safeVolumes `
    -RequestedBytes $requested -ReserveBytes $reserve -PagingRootKey 'D:') 'Safe calculated volumes were rejected.'
Assert-BeygramSpikeTrue (Test-BeygramVolumeSafety -Volumes @(
    (New-BeygramVolumeSnapshot -RootKey 'D:' -Code 'REFS' -FreeBytes ($requested + $reserve))) `
    -RequestedBytes $requested -ReserveBytes $reserve -PagingRootKey 'D:') 'Paging volume exactly at request plus reserve was rejected.'
Assert-BeygramSpikeTrue (-not (Test-BeygramVolumeSafety -Volumes @(
    (New-BeygramVolumeSnapshot -RootKey 'D:' -Code 'REFS' -FreeBytes ($requested + $reserve - 1))) `
    -RequestedBytes $requested -ReserveBytes $reserve -PagingRootKey 'D:')) 'Paging volume below request plus reserve was accepted.'
Assert-BeygramSpikeTrue (-not (Test-BeygramVolumeSafety -Volumes @(
    (New-BeygramVolumeSnapshot -RootKey 'D:' -Code 'REFS' -FreeBytes (100 * $GiB)),
    (New-BeygramVolumeSnapshot -RootKey 'C:' -Code 'NTFS' -FreeBytes ($reserve - 1))) `
    -RequestedBytes $requested -ReserveBytes $reserve -PagingRootKey 'D:')) 'A workspace/temp/output volume below reserve was accepted.'
Assert-BeygramSpikeTrue (-not (Test-BeygramVolumeSafety -Volumes @(
    (New-BeygramVolumeSnapshot -RootKey 'D:' -Code 'FAT32' -FreeBytes (100 * $GiB))) `
    -RequestedBytes $requested -ReserveBytes $reserve -PagingRootKey 'D:')) 'A non-allowlisted filesystem code was accepted.'
Assert-BeygramSpikeTrue (-not (Test-BeygramVolumeSafety -Volumes @(
    (New-BeygramVolumeSnapshot -RootKey 'D:' -Code 'REFS' -FreeBytes $null)) `
    -RequestedBytes $requested -ReserveBytes $reserve -PagingRootKey 'D:')) 'A missing effective-free value was accepted.'
Assert-BeygramSpikeTrue (-not (Test-BeygramVolumeSafety -Volumes @(
    (New-BeygramVolumeSnapshot -RootKey 'E:' -Code 'NTFS' -FreeBytes (100 * $GiB))) `
    -RequestedBytes $requested -ReserveBytes $reserve -PagingRootKey 'D:')) 'Volumes without the paging volume were accepted.'
Assert-BeygramSpikeTrue (-not (Test-BeygramVolumeSafety -Volumes @() `
    -RequestedBytes $requested -ReserveBytes $reserve -PagingRootKey 'D:')) 'An empty volume set was accepted.'

# The pre-existing pagefile must remain active at its exact allocation.
$beforePagefiles = @([pscustomobject]@{ Name = 'C:\pagefile.sys'; AllocatedBaseSizeMiB = [long]20261 })
Assert-BeygramSpikeTrue (Test-BeygramOldPagefilesRetained -BeforePagefiles $beforePagefiles `
    -AfterPagefiles @(
        [pscustomobject]@{ Name = 'C:\pagefile.sys'; AllocatedBaseSizeMiB = [long]20261 },
        [pscustomobject]@{ Name = 'D:\pagefile.sys'; AllocatedBaseSizeMiB = [long]32768 })) 'A retained old pagefile was rejected.'
Assert-BeygramSpikeTrue (-not (Test-BeygramOldPagefilesRetained -BeforePagefiles $beforePagefiles `
    -AfterPagefiles @([pscustomobject]@{ Name = 'D:\pagefile.sys'; AllocatedBaseSizeMiB = [long]32768 }))) 'A missing old pagefile was accepted as retained.'
Assert-BeygramSpikeTrue (-not (Test-BeygramOldPagefilesRetained -BeforePagefiles $beforePagefiles `
    -AfterPagefiles @([pscustomobject]@{ Name = 'C:\pagefile.sys'; AllocatedBaseSizeMiB = [long]20260 }))) 'A resized old pagefile was accepted as retained.'
Assert-BeygramSpikeTrue (-not (Test-BeygramOldPagefilesRetained -BeforePagefiles @() `
    -AfterPagefiles @($beforePagefiles))) 'An empty before set was accepted as retained.'

# Root keys are case-insensitive drive letters.
Assert-BeygramSpikeTrue ((Get-BeygramPagefileRootKey -Path 'd:\pagefile.sys') -ceq 'D:') 'Lowercase pagefile root was not normalized.'
Assert-BeygramSpikeTrue ((Get-BeygramPagefileRootKey -Path 'D:\') -ceq 'D:') 'Drive root was not normalized.'

# Commit-limit proof: the full requested increase (minus page rounding
# tolerance) is required; a partial increase is not a proof.
$before = [long](35564 * $MiB)
Assert-BeygramSpikeTrue (Test-BeygramCommitLimitIncrease `
    -BeforeBytes $before -AfterBytes ($before + $requested) -RequestedBytes $requested) `
    'A full requested commit-limit increase was rejected.'
Assert-BeygramSpikeTrue (Test-BeygramCommitLimitIncrease `
    -BeforeBytes $before -AfterBytes ($before + $requested - 32 * $MiB) -RequestedBytes $requested) `
    'A requested increase within page-rounding tolerance was rejected.'
Assert-BeygramSpikeTrue (-not (Test-BeygramCommitLimitIncrease `
    -BeforeBytes $before -AfterBytes ($before + 1 * $GiB) -RequestedBytes $requested)) `
    'A partial commit-limit increase was accepted as proof.'
Assert-BeygramSpikeTrue (-not (Test-BeygramCommitLimitIncrease `
    -BeforeBytes $before -AfterBytes $before -RequestedBytes $requested)) `
    'An unchanged commit limit was accepted as proof.'
Assert-BeygramSpikeTrue (-not (Test-BeygramCommitLimitIncrease `
    -BeforeBytes $before -AfterBytes ($before + $requested) -RequestedBytes 0)) `
    'A zero request was accepted.'

# Observed baseline from run 48934704630: a full +32 GiB delta passes, the
# earlier +16 GiB delta does not prove the fixed 32 GiB request.
$observedBefore = [long]20261367808
Assert-BeygramSpikeTrue (Test-BeygramCommitLimitIncrease `
    -BeforeBytes $observedBefore -AfterBytes ($observedBefore + $requested) `
    -RequestedBytes $requested) `
    'A full 32 GiB increase from the observed baseline was rejected.'
Assert-BeygramSpikeTrue (-not (Test-BeygramCommitLimitIncrease `
    -BeforeBytes $observedBefore -AfterBytes ($observedBefore + (16 * $GiB)) `
    -RequestedBytes $requested)) `
    'A 16 GiB increase was accepted as proof of a 32 GiB request.'

# The new pagefile must be active at exactly 32768 MiB for this spike.
Assert-BeygramSpikeTrue (Test-BeygramNewPagefileAllocatedSize `
    -AllocatedMiB 32768 -RequestedBytes $requested) `
    'An exact 32768 MiB allocation was rejected.'
Assert-BeygramSpikeTrue (-not (Test-BeygramNewPagefileAllocatedSize `
    -AllocatedMiB 16384 -RequestedBytes $requested)) `
    'A 16384 MiB allocation was accepted for a 32 GiB request.'
Assert-BeygramSpikeTrue (-not (Test-BeygramNewPagefileAllocatedSize `
    -AllocatedMiB 32767 -RequestedBytes $requested)) `
    'A 32767 MiB allocation was accepted for a 32 GiB request.'
Assert-BeygramSpikeTrue (-not (Test-BeygramNewPagefileAllocatedSize `
    -AllocatedMiB 0 -RequestedBytes $requested)) `
    'A zero allocation was accepted.'

# Startup live headroom: the observed +32 GiB limit minus the observed
# startup commit total (2663972864 bytes, run 48934704630) clears the
# 45 GiB floor; the earlier +16 GiB limit does not.
$observedAfterTotal = [long]2663972864
$observedAfterLimit32 = $observedBefore + $requested
$observedAfterLimit16 = $observedBefore + (16 * $GiB)
Assert-BeygramSpikeTrue (Test-BeygramStartupHeadroom `
    -CommitLimitBytes $observedAfterLimit32 -CommitTotalBytes $observedAfterTotal `
    -MinimumHeadroomBytes (45 * $GiB)) `
    'The observed +32 GiB startup headroom was rejected.'
Assert-BeygramSpikeTrue (-not (Test-BeygramStartupHeadroom `
    -CommitLimitBytes $observedAfterLimit16 -CommitTotalBytes $observedAfterTotal `
    -MinimumHeadroomBytes (45 * $GiB))) `
    'The +16 GiB startup headroom was accepted against the 45 GiB floor.'
Assert-BeygramSpikeTrue (Test-BeygramStartupHeadroom `
    -CommitLimitBytes ($observedAfterTotal + (45 * $GiB)) `
    -CommitTotalBytes $observedAfterTotal -MinimumHeadroomBytes (45 * $GiB)) `
    'Headroom exactly at the 45 GiB floor was rejected.'
Assert-BeygramSpikeTrue (-not (Test-BeygramStartupHeadroom `
    -CommitLimitBytes ($observedAfterTotal + (45 * $GiB) - 1) `
    -CommitTotalBytes $observedAfterTotal -MinimumHeadroomBytes (45 * $GiB))) `
    'Headroom one byte below the 45 GiB floor was accepted.'

# Selected-volume free space after creation must keep the 10 GiB reserve.
Assert-BeygramSpikeTrue (Test-BeygramVolumeFreeReserve `
    -FreeBytes $reserve -ReserveBytes $reserve) `
    'Free space exactly at the reserve was rejected.'
Assert-BeygramSpikeTrue (-not (Test-BeygramVolumeFreeReserve `
    -FreeBytes ($reserve - 1) -ReserveBytes $reserve)) `
    'Free space below the reserve was accepted.'

# Test the native wrapper's pure sizing decision; Add-Type compiles the helper
# but these calls neither touch a real token nor create a pagefile.
Initialize-BeygramSpikeNative
Assert-BeygramSpikeTrue ([BeygramCommitSpike.Native]::IsExpectedPrivilegeSizingResult($false, 122, 16)) 'The expected insufficient-buffer response was rejected.'
Assert-BeygramSpikeTrue ([BeygramCommitSpike.Native]::IsExpectedPrivilegeSizingResult($false, 122, 4)) 'The minimum token response size was rejected.'
Assert-BeygramSpikeTrue (-not [BeygramCommitSpike.Native]::IsExpectedPrivilegeSizingResult($false, 5, 16)) 'Access denied was accepted as a sizing response.'
Assert-BeygramSpikeTrue (-not [BeygramCommitSpike.Native]::IsExpectedPrivilegeSizingResult($true, 122, 16)) 'An unexpected sizing-call success was accepted.'
Assert-BeygramSpikeTrue (-not [BeygramCommitSpike.Native]::IsExpectedPrivilegeSizingResult($false, 122, 3)) 'A payload smaller than the privilege count was accepted.'
Assert-BeygramSpikeTrue (-not [BeygramCommitSpike.Native]::IsExpectedPrivilegeSizingResult($false, 122, 65537)) 'An oversized token payload was accepted.'

# NTSTATUS names used in spike evidence.
Assert-BeygramSpikeTrue ((ConvertTo-BeygramNtStatusName -StatusHex 'c0000061') -ceq 'STATUS_PRIVILEGE_NOT_HELD') 'Privilege NTSTATUS mapping changed.'
Assert-BeygramSpikeTrue ((ConvertTo-BeygramNtStatusName -StatusHex '00000000') -ceq 'STATUS_SUCCESS') 'Success NTSTATUS mapping changed.'
Assert-BeygramSpikeTrue ((ConvertTo-BeygramNtStatusName -StatusHex 'DEADBEEF') -ceq 'UNKNOWN_NTSTATUS') 'Unknown NTSTATUS mapping changed.'
Assert-BeygramSpikeTrue ((ConvertTo-BeygramNtStatusName -StatusHex '') -ceq 'UNKNOWN_NTSTATUS') 'Empty NTSTATUS mapping changed.'

# Source guards: the helper must stay a bounded activation. It must never
# write pagefile startup settings, download or spawn anything, emit
# arbitrary exception text, or touch credentials beyond refusing them.
$probeText = [IO.File]::ReadAllText($helper)
# The header explains why startup settings are not used; forbid executable
# uses by scanning only non-comment lines of the probe.
$probeCode = (@(
    foreach ($line in ($probeText -split "`r?`n")) {
        if ($line.TrimStart() -notmatch '^#') {
            $line
        }
    }
) -join "`n")
foreach ($forbidden in @(
        'Win32_PageFileSetting',
        'PagingFiles',
        'Invoke-WebRequest',
        'Invoke-RestMethod',
        'Start-BitsTransfer',
        'Start-Process',
        'Invoke-CimMethod',
        'Set-CimInstance',
        'New-CimInstance',
        'Registry::',
        '.Exception.',
        'GITHUB_TOKEN',
        'build-windows.ps1',
        'windows.yml',
        'BEYGRAM_API_ID',
        'BEYGRAM_API_HASH')) {
    Assert-BeygramSpikeTrue (-not $probeCode.Contains($forbidden)) "Probe code contains forbidden token: $forbidden"
}
Assert-BeygramSpikeTrue (-not $probeText.Contains('.Exception.')) 'Probe text reads arbitrary exception details.'
Assert-BeygramSpikeTrue (-not $probeText.Contains('ConvertTo-BeygramSafeErrorMessage')) 'Probe still sanitizes exception text instead of using allowlisted codes.'
Assert-BeygramSpikeTrue ($probeText.Contains('NtCreatePagingFile')) 'Probe no longer calls NtCreatePagingFile.'
Assert-BeygramSpikeTrue ($probeText.Contains('GetPerformanceInfo')) 'Probe no longer measures GetPerformanceInfo.'
Assert-BeygramSpikeTrue ($probeText.Contains('SeCreatePagefilePrivilege')) 'Probe no longer checks SeCreatePagefilePrivilege.'
Assert-BeygramSpikeTrue ($probeText.Contains('IAcceptActivePagefileOnDisposableRunner')) 'Probe lost its disposable-runner accept guard.'
Assert-BeygramSpikeTrue ($probeText.Contains('TotalFreeSpace') -and $probeText.Contains('AvailableFreeSpace')) 'Probe does not measure both local volume and caller-available space.'
Assert-BeygramSpikeTrue ($probeText.Contains('selected_volume_free_before_bytes')) 'Probe does not record selected-volume free space before creation.'
Assert-BeygramSpikeTrue ($probeText.Contains('selected_volume_free_after_bytes')) 'Probe does not record selected-volume free space after creation.'
Assert-BeygramSpikeTrue ($probeText.Contains('Test-BeygramStartupHeadroom')) 'Probe does not enforce the startup headroom floor.'
Assert-BeygramSpikeTrue ($probeText.Contains('Test-BeygramNewPagefileAllocatedSize')) 'Probe does not enforce the exact allocated pagefile size.'
Assert-BeygramSpikeTrue ($probeText.Contains('Test-BeygramPagefileActivationContext')) 'Probe does not enforce the hosted guard context.'
Assert-BeygramSpikeTrue ($probeText.Contains('ConvertTo-BeygramFilesystemCode')) 'Probe does not map filesystem types to allowlisted codes.'
Assert-BeygramSpikeTrue ($probeText.Contains('Test-BeygramVolumeSafety')) 'Probe does not enforce calculated volume safety.'
Assert-BeygramSpikeTrue ($probeText.Contains('Test-BeygramOldPagefilesRetained')) 'Probe does not verify the old pagefile is retained.'
Assert-BeygramSpikeTrue ($probeText.Contains('error_code')) 'Probe evidence has no allowlisted error code.'
Assert-BeygramSpikeTrue ($probeText.Contains('workspace_volume_free_before_bytes')) 'Probe does not record workspace volume free space before creation.'
Assert-BeygramSpikeTrue ($probeText.Contains('temp_volume_free_before_bytes')) 'Probe does not record temp volume free space before creation.'
Assert-BeygramSpikeTrue ($probeText.Contains('output_volume_free_before_bytes')) 'Probe does not record output volume free space before creation.'
Assert-BeygramSpikeTrue ($probeText.Contains('OLD_PAGEFILE_NOT_RETAINED')) 'Probe does not fail when the old pagefile is not retained.'
Assert-BeygramSpikeTrue ($probeText.Contains('GUARD_CONTEXT_DENIED')) 'Probe does not fail closed on a denied guard context.'

Write-Host 'BeyGram commit-headroom activation fixture passed.'
exit 0
