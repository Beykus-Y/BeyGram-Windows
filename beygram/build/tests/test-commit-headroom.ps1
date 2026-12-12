# Focused fixture for the commit-headroom spike decision logic.
# Runs on any PowerShell host (including Linux): it dot-sources the probe,
# which must not execute the spike when dot-sourced, and exercises only the
# pure validation helpers. No Windows pagefile is ever created here.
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

# Drive decision: enough free space for size + reserve, no active pagefile
# on the volume, largest free space wins.
$requested = 32 * $GiB
$decision = Get-BeygramSpikeDriveDecision `
    -Drives @(
        [pscustomobject]@{ Root = 'C:\'; TotalFreeSpace = 20 * $GiB; AvailableFreeSpace = 20 * $GiB },
        [pscustomobject]@{ Root = 'D:\'; TotalFreeSpace = 100 * $GiB; AvailableFreeSpace = 100 * $GiB },
        [pscustomobject]@{ Root = 'E:\'; TotalFreeSpace = 150 * $GiB; AvailableFreeSpace = 150 * $GiB }
    ) `
    -RequestedBytes $requested `
    -ReserveBytes $reserve `
    -ActivePagefiles @('E:\pagefile.sys')
Assert-BeygramSpikeTrue ($null -ne $decision) 'No drive was selected for a valid fixture.'
Assert-BeygramSpikeTrue ($decision.Root -ceq 'D:\') 'The active-pagefile volume or a too-small volume was selected.'

# Reserve guard: exactly size + reserve is eligible, one byte less is not.
$exact = Get-BeygramSpikeDriveDecision `
    -Drives @([pscustomobject]@{ Root = 'D:\'; TotalFreeSpace = ($requested + $reserve); AvailableFreeSpace = ($requested + $reserve) }) `
    -RequestedBytes $requested -ReserveBytes $reserve -ActivePagefiles @()
Assert-BeygramSpikeTrue ($null -ne $exact) 'A volume with exactly size + reserve was rejected.'
$short = Get-BeygramSpikeDriveDecision `
    -Drives @([pscustomobject]@{ Root = 'D:\'; TotalFreeSpace = ($requested + $reserve - 1); AvailableFreeSpace = ($requested + $reserve - 1) }) `
    -RequestedBytes $requested -ReserveBytes $reserve -ActivePagefiles @()
Assert-BeygramSpikeTrue ($null -eq $short) 'A volume below size + reserve was selected.'

# Both pre-creation selection and post-creation measurement use the same
# conservative minimum. A large physical volume cannot bypass a caller quota.
$quotaVolume = [pscustomobject]@{
    Root = 'D:\'; TotalFreeSpace = 100 * $GiB; AvailableFreeSpace = ($requested + $reserve - 1)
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
    -Drives @([pscustomobject]@{ Root = 'D:\'; TotalFreeSpace = 100 * $GiB; AvailableFreeSpace = 100 * $GiB }) `
    -RequestedBytes $requested -ReserveBytes $reserve `
    -ActivePagefiles @('D:\pagefile.sys')
Assert-BeygramSpikeTrue ($null -eq $blocked) 'A volume with an active pagefile was selected.'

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

# Source guards: the probe must stay a bounded proof. It must never write
# pagefile startup settings, download anything, or touch the credentialed
# production build.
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
        'build-windows.ps1',
        'windows.yml',
        'BEYGRAM_API_ID',
        'BEYGRAM_API_HASH')) {
    Assert-BeygramSpikeTrue (-not $probeCode.Contains($forbidden)) "Probe code contains forbidden token: $forbidden"
}
Assert-BeygramSpikeTrue ($probeText.Contains('NtCreatePagingFile')) 'Probe no longer calls NtCreatePagingFile.'
Assert-BeygramSpikeTrue ($probeText.Contains('GetPerformanceInfo')) 'Probe no longer measures GetPerformanceInfo.'
Assert-BeygramSpikeTrue ($probeText.Contains('SeCreatePagefilePrivilege')) 'Probe no longer checks SeCreatePagefilePrivilege.'
Assert-BeygramSpikeTrue ($probeText.Contains('IAcceptActivePagefileOnDisposableRunner')) 'Probe lost its disposable-runner accept guard.'
Assert-BeygramSpikeTrue ($probeText.Contains('TotalFreeSpace') -and $probeText.Contains('AvailableFreeSpace')) 'Probe does not measure both local volume and caller-available space.'
Assert-BeygramSpikeTrue ($probeText.Contains('selected_volume_free_before_bytes')) 'Probe does not record selected-volume free space before creation.'
Assert-BeygramSpikeTrue ($probeText.Contains('selected_volume_free_after_bytes')) 'Probe does not record selected-volume free space after creation.'
Assert-BeygramSpikeTrue ($probeText.Contains('Test-BeygramStartupHeadroom')) 'Probe does not enforce the startup headroom floor.'
Assert-BeygramSpikeTrue ($probeText.Contains('Test-BeygramNewPagefileAllocatedSize')) 'Probe does not enforce the exact allocated pagefile size.'

Write-Host 'BeyGram commit-headroom spike fixture passed.'
exit 0
