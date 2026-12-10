# Launch the unpacked executable once with a fresh throwaway profile; no account.
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$Exe,
    [ValidateRange(1, 120)][int]$StartupSeconds = 100
)

$ErrorActionPreference = 'Stop'
$Exe = (Resolve-Path -LiteralPath $Exe).Path
$info = (Get-Item -LiteralPath $Exe).VersionInfo
if ($info.ProductName -cne 'BeyGram Desktop' -or
    $info.FileDescription -cne 'BeyGram Desktop' -or
    $info.ProductVersion -cnotmatch '^\d+\.\d+\.\d+\.\d+$') {
    throw 'Windows executable does not carry the BeyGram product identity.'
}

Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class BeyGramColdWindow {
    [StructLayout(LayoutKind.Sequential)] public struct Rect { public int Left, Top, Right, Bottom; }
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr hwnd);
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr hwnd, out Rect rect);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hwnd, out uint pid);
    [DllImport("user32.dll", SetLastError = true)]
    public static extern IntPtr SendMessageTimeout(IntPtr hwnd, uint msg, UIntPtr w, IntPtr l, uint flags, uint timeout, out UIntPtr result);
}
'@

$profile = Join-Path ([IO.Path]::GetTempPath()) "beygram-profile-$([Guid]::NewGuid())"
New-Item -ItemType Directory -Path $profile -ErrorAction Stop | Out-Null
$p = $null
try {
    $start = [Diagnostics.ProcessStartInfo]::new($Exe)
    $start.UseShellExecute = $false
    $start.WorkingDirectory = Split-Path -Parent $Exe
    $start.ArgumentList.Add('-workdir')
    $start.ArgumentList.Add($profile)
    $start.ArgumentList.Add('-noupdate')
    $p = [Diagnostics.Process]::Start($start)
    $timer = [Diagnostics.Stopwatch]::StartNew()
    while ($timer.Elapsed.TotalSeconds -lt $StartupSeconds) {
        $p.Refresh()
        if ($p.HasExited) { throw "Application exited early (exit $($p.ExitCode))." }
        $hwnd = $p.MainWindowHandle
        [uint32]$owner = 0
        [UIntPtr]$reply = [UIntPtr]::Zero
        $rect = [BeyGramColdWindow+Rect]::new()
        if ($hwnd -ne [IntPtr]::Zero -and [BeyGramColdWindow]::IsWindowVisible($hwnd) -and
            [BeyGramColdWindow]::GetWindowThreadProcessId($hwnd, [ref]$owner) -ne 0 -and $owner -eq $p.Id -and
            [BeyGramColdWindow]::GetClientRect($hwnd, [ref]$rect) -and $rect.Right -ge 320 -and $rect.Bottom -ge 200 -and
            [BeyGramColdWindow]::SendMessageTimeout($hwnd, 0, [UIntPtr]::Zero, [IntPtr]::Zero, 2, 2000, [ref]$reply) -ne [IntPtr]::Zero -and
            (Test-Path -LiteralPath (Join-Path $profile 'tdata') -PathType Container)) {
            Write-Host "Cold startup passed: visible, responsive $($rect.Right)x$($rect.Bottom) window, fresh tdata, no login."
            return
        }
        Start-Sleep -Milliseconds 500
    }
    throw 'No responsive visible window owned by the launched process with a newly initialized profile.'
} finally {
    if ($null -ne $p) {
        if (-not $p.HasExited) {
            $p.Kill($true)
            if (-not $p.WaitForExit(5000)) { throw 'Cold-start process did not terminate.' }
        }
        $p.Dispose()
    }
    Remove-Item -LiteralPath $profile -Recurse -Force
}
