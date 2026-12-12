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

# Bounded fixed sizing: 8-32 GiB accepted, anything else rejected.
Assert-BeygramSpikeTrue (-not (Test-BeygramSpikeSizeGiB -SizeGiB 7)) 'Size below the spike bound was accepted.'
Assert-BeygramSpikeTrue (Test-BeygramSpikeSizeGiB -SizeGiB 8) 'Size 8 GiB was rejected.'
Assert-BeygramSpikeTrue (Test-BeygramSpikeSizeGiB -SizeGiB 16) 'Size 16 GiB was rejected.'
Assert-BeygramSpikeTrue (Test-BeygramSpikeSizeGiB -SizeGiB 32) 'Size 32 GiB was rejected.'
Assert-BeygramSpikeTrue (-not (Test-BeygramSpikeSizeGiB -SizeGiB 33)) 'Size above the spike bound was accepted.'

# Drive decision: enough free space for size + reserve, no active pagefile
# on the volume, largest free space wins.
$requested = 16 * $GiB
$decision = Get-BeygramSpikeDriveDecision `
    -Drives @(
        [pscustomobject]@{ Root = 'C:\'; FreeBytes = 20 * $GiB },
        [pscustomobject]@{ Root = 'D:\'; FreeBytes = 100 * $GiB },
        [pscustomobject]@{ Root = 'E:\'; FreeBytes = 150 * $GiB }
    ) `
    -RequestedBytes $requested `
    -ReserveBytes $reserve `
    -ActivePagefiles @('E:\pagefile.sys')
Assert-BeygramSpikeTrue ($null -ne $decision) 'No drive was selected for a valid fixture.'
Assert-BeygramSpikeTrue ($decision.Root -ceq 'D:\') 'The active-pagefile volume or a too-small volume was selected.'

# Reserve guard: exactly size + reserve is eligible, one byte less is not.
$exact = Get-BeygramSpikeDriveDecision `
    -Drives @([pscustomobject]@{ Root = 'D:\'; FreeBytes = ($requested + $reserve) }) `
    -RequestedBytes $requested -ReserveBytes $reserve -ActivePagefiles @()
Assert-BeygramSpikeTrue ($null -ne $exact) 'A volume with exactly size + reserve was rejected.'
$short = Get-BeygramSpikeDriveDecision `
    -Drives @([pscustomobject]@{ Root = 'D:\'; FreeBytes = ($requested + $reserve - 1) }) `
    -RequestedBytes $requested -ReserveBytes $reserve -ActivePagefiles @()
Assert-BeygramSpikeTrue ($null -eq $short) 'A volume below size + reserve was selected.'

# An active pagefile on the only eligible volume blocks selection entirely;
# extension mode must never be inferred from this helper.
$blocked = Get-BeygramSpikeDriveDecision `
    -Drives @([pscustomobject]@{ Root = 'D:\'; FreeBytes = 100 * $GiB }) `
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

Write-Host 'BeyGram commit-headroom spike fixture passed.'
exit 0
