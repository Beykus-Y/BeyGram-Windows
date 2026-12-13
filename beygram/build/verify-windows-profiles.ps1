# Run only disposable copies and synthetic profiles. No account or real crash data.
[CmdletBinding()]
param([Parameter(Mandatory = $true)][string]$Exe)
$ErrorActionPreference = 'Stop'

Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class BeyGramProfileWindow {
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr hwnd);
    [DllImport("user32.dll", SetLastError = true)]
    public static extern IntPtr SendMessageTimeout(IntPtr hwnd, uint msg, UIntPtr w, IntPtr l, uint flags, uint timeout, out UIntPtr result);
}
'@

$fixture = Join-Path ([IO.Path]::GetTempPath()) "beygram-isolation-$([Guid]::NewGuid())"
$coLocated = Join-Path $fixture 'shared-exes'
$fakeAppData = Join-Path $fixture 'appdata'
$portable = Join-Path $fixture 'isolated-old-beygram'
$profile = Join-Path $fakeAppData 'BeyGram Desktop'
$exeCopy = Join-Path $coLocated 'BeyGram.exe'
$marker = '.beygram-profile'

function Write-FixtureFile([string]$Path, [string]$Text) {
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $Path) | Out-Null
    [IO.File]::WriteAllText($Path, $Text)
}

function Start-FixtureClient([string]$ProfilePath, [string[]]$Extra = @()) {
    $start = [Diagnostics.ProcessStartInfo]::new($exeCopy)
    $start.UseShellExecute = $false
    $start.WorkingDirectory = $coLocated
    $start.Environment['APPDATA'] = $fakeAppData
    $start.ArgumentList.Add('-noupdate')
    if ($ProfilePath) {
        $start.ArgumentList.Add('-workdir')
        $start.ArgumentList.Add($ProfilePath)
    }
    foreach ($arg in $Extra) { $start.ArgumentList.Add($arg) }
    return [Diagnostics.Process]::Start($start)
}

function Stop-FixtureClient([Diagnostics.Process]$Process) {
    try {
        if (-not $Process.HasExited) {
            $Process.Kill($true)
            if (-not $Process.WaitForExit(5000)) { throw 'Synthetic profile process did not terminate.' }
        }
    } finally { $Process.Dispose() }
}

function Assert-FixtureWindow([string]$ProfilePath, [string]$ExpectedDirectory, [string[]]$Extra = @()) {
    $client = Start-FixtureClient $ProfilePath $Extra
    try {
        $until = [DateTime]::UtcNow.AddSeconds(35)
        while ([DateTime]::UtcNow -lt $until) {
            $client.Refresh()
            if ($client.HasExited) { throw "Synthetic profile launch exited ($($client.ExitCode))." }
            $window = $client.MainWindowHandle
            [UIntPtr]$reply = [UIntPtr]::Zero
            $initialized = (Test-Path -LiteralPath (Join-Path $ExpectedDirectory $marker) -PathType Leaf) -and
                (Test-Path -LiteralPath (Join-Path $ExpectedDirectory 'tdata\usertag') -PathType Leaf)
            if ($initialized -and $window -ne [IntPtr]::Zero -and [BeyGramProfileWindow]::IsWindowVisible($window) -and
                [BeyGramProfileWindow]::SendMessageTimeout($window, 0, [UIntPtr]::Zero, [UIntPtr]::Zero, 2, 2000, [ref]$reply) -ne [IntPtr]::Zero) {
                return
            }
            Start-Sleep -Milliseconds 250
        }
        throw 'No responsive client window using the expected isolated profile.'
    } finally { Stop-FixtureClient $client }
}

function Assert-ProfileRefused([string]$ProfilePath, [string[]]$Extra = @()) {
    $client = Start-FixtureClient $ProfilePath $Extra
    try {
        if (-not $client.WaitForExit(10000) -or $client.ExitCode -ne 1) {
            throw 'BeyGram did not refuse the conflicting profile.'
        }
    } finally { Stop-FixtureClient $client }
}

try {
    New-Item -ItemType Directory -Force -Path $coLocated | Out-Null
    Copy-Item -LiteralPath (Resolve-Path -LiteralPath $Exe).Path -Destination $exeCopy
    $modules = Join-Path (Split-Path -Parent $Exe) 'modules'
    if (Test-Path -LiteralPath $modules -PathType Container) {
        Copy-Item -LiteralPath $modules -Destination $coLocated -Recurse
    }
    $upstream = @{
        'Telegram.exe' = 'sentinel, never executed'
        'tdata\external.txt' = 'upstream data beside executable'
        'TelegramAlpha_data\tdata\alpha' = 'upstream alpha never moved'
        'TelegramBeta_data\tdata\beta' = 'upstream beta never moved'
        'TelegramForcePortable\tdata\protected.txt' = 'upstream portable never adopted'
    }
    foreach ($key in $upstream.Keys) { Write-FixtureFile (Join-Path $coLocated $key) $upstream[$key] }
    $upstreamProfile = Join-Path $fakeAppData 'Telegram Desktop\tdata\protected.txt'
    Write-FixtureFile $upstreamProfile 'upstream AppData untouched'

    # Existing brand-specific AppData is retained, no explicit workdir needed.
    $defaultSentinel = Join-Path $profile 'tdata\existing-beygram.txt'
    Write-FixtureFile $defaultSentinel 'existing BeyGram data'
    $mixedDefault = Join-Path $profile 'Telegram.exe'
    Write-FixtureFile $mixedDefault 'upstream executable sentinel'
    Assert-ProfileRefused ''
    if ((Test-Path -LiteralPath (Join-Path $profile $marker)) -or
        (Test-Path -LiteralPath (Join-Path $profile 'log.txt')) -or
        [IO.File]::ReadAllText($mixedDefault) -cne 'upstream executable sentinel' -or
        [IO.File]::ReadAllText($defaultSentinel) -cne 'existing BeyGram data') {
        throw 'A conflicting default folder was modified before ownership.'
    }
    Remove-Item -LiteralPath $mixedDefault
    Assert-FixtureWindow '' $profile
    if ([IO.File]::ReadAllText($defaultSentinel) -cne 'existing BeyGram data') {
        throw 'Existing BeyGram data did not survive the default startup.'
    }
    Assert-ProfileRefused $coLocated @('-adopt-beygram-profile')
    if (Test-Path -LiteralPath (Join-Path $coLocated $marker)) { throw 'Ambiguous directory was marked.' }
    foreach ($key in $upstream.Keys) {
        if ([IO.File]::ReadAllText((Join-Path $coLocated $key)) -cne $upstream[$key]) {
            throw 'A co-located upstream file was changed.'
        }
    }
    if ([IO.File]::ReadAllText($upstreamProfile) -cne 'upstream AppData untouched') {
        throw 'The upstream AppData profile was changed.'
    }

    # A prior isolated BeyGram profile can explicitly be adopted and reused.
    $oldTag = Join-Path $portable 'tdata\usertag'
    $oldWork = $portable.Replace('\', '/')
    Write-FixtureFile (Join-Path $portable 'log.txt') ("[2026.01.01 00:00:00] BeyGram Desktop: test, Telegram Desktop base: test" +
        [Environment]::NewLine + "[2026.01.01 00:00:01] Working dir: $oldWork/")
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $oldTag) | Out-Null
    $tag = [byte[]](9, 8, 7, 6, 5, 4, 3, 2)
    [IO.File]::WriteAllBytes($oldTag, $tag)
    Assert-FixtureWindow $portable $portable @('-adopt-beygram-profile')
    Assert-FixtureWindow $portable $portable
    if (([Convert]::ToHexString([IO.File]::ReadAllBytes($oldTag))) -cne [Convert]::ToHexString($tag)) {
        throw 'Previously owned tag did not survive adoption.'
    }
    $markedConflict = Join-Path $portable 'TelegramForcePortable\tdata\protected.txt'
    Write-FixtureFile $markedConflict 'new upstream profile sentinel'
    $markerBefore = (Get-FileHash -LiteralPath (Join-Path $portable $marker) -Algorithm SHA256).Hash
    $logBefore = (Get-FileHash -LiteralPath (Join-Path $portable 'log.txt') -Algorithm SHA256).Hash
    Assert-ProfileRefused $portable
    if ((Get-FileHash -LiteralPath (Join-Path $portable $marker) -Algorithm SHA256).Hash -cne $markerBefore -or
        (Get-FileHash -LiteralPath (Join-Path $portable 'log.txt') -Algorithm SHA256).Hash -cne $logBefore -or
        [IO.File]::ReadAllText($markedConflict) -cne 'new upstream profile sentinel') {
        throw 'A conflicting marked folder was modified.'
    }
    Remove-Item -LiteralPath (Join-Path $portable 'TelegramForcePortable') -Recurse -Force
    Assert-FixtureWindow $portable $portable

    # The synthetic prior crash uses disposable data; the real recovery
    # window must be responsive even for an old tester profile.
    $crash = Join-Path $portable 'tdata\working'
    Write-FixtureFile (Join-Path $portable 'tdata\devversion') '1'
    $dump = Join-Path $portable 'tdata\dumps\beygram-fixture.dmp'
    Write-FixtureFile $dump 'synthetic-only fixture'
    Write-FixtureFile $crash ("Username: fixture-user" + [Environment]::NewLine + "Minidump: beygram-fixture.dmp")
    Assert-FixtureWindow $portable $portable
    if (-not (Test-Path -LiteralPath $crash -PathType Leaf) -or
        [IO.File]::ReadAllText($dump) -cne 'synthetic-only fixture') {
        throw 'Synthetic local crash report or dump did not survive showing the recovery window.'
    }
    $profileLog = Join-Path $portable 'log.txt'
    if (-not (Select-String -LiteralPath $profileLog -SimpleMatch 'BeyGram local-only crash recovery opened.' -Quiet)) {
        throw 'The responsive window was not confirmed to be local crash recovery.'
    }
    Write-Host 'BEYGRAM_PROFILE_ISOLATION_AND_LOCAL_CRASH_WINDOW_PASSED'
} finally {
    if (Test-Path -LiteralPath $fixture) { Remove-Item -LiteralPath $fixture -Recurse -Force }
}
