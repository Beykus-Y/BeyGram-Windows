# Smoke-tests a built BeyGram.exe without touching real account data.
#
# Starts the client in an isolated working folder, waits for the login window,
# verifies the executable metadata, checks single-instance behaviour, captures
# a screenshot when an interactive desktop is available and closes it again.

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$Exe,
    [string]$WorkDir = (Join-Path $env:TEMP 'beygram-smoke'),
    [int]$StartupSeconds = 25,
    [string]$Screenshot
)

$ErrorActionPreference = 'Stop'
$Exe = (Resolve-Path $Exe).Path
if (Test-Path $WorkDir) {
    Remove-Item -Recurse -Force $WorkDir
}
New-Item -ItemType Directory -Force $WorkDir | Out-Null

$info = (Get-Item $Exe).VersionInfo
Write-Host "ProductName:    $($info.ProductName)"
Write-Host "FileDescription:$($info.FileDescription)"
Write-Host "FileVersion:    $($info.FileVersion)"
Write-Host "ProductVersion: $($info.ProductVersion)"
Write-Host "CompanyName:    $($info.CompanyName)"

if ($info.ProductName -ne 'BeyGram Desktop') {
    throw "Unexpected ProductName: $($info.ProductName)"
}
if ($info.FileDescription -ne 'BeyGram Desktop') {
    throw "Unexpected FileDescription: $($info.FileDescription)"
}

Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class BeyGramWindow {
    [StructLayout(LayoutKind.Sequential)]
    public struct RECT { public int Left, Top, Right, Bottom; }
    [DllImport("user32.dll")]
    public static extern bool GetWindowRect(IntPtr hWnd, out RECT rect);
    [DllImport("user32.dll")]
    public static extern bool SetForegroundWindow(IntPtr hWnd);
}
"@

function Wait-Window($process, $timeoutSeconds) {
    $deadline = (Get-Date).AddSeconds($timeoutSeconds)
    while ((Get-Date) -lt $deadline) {
        $process.Refresh()
        if ($process.HasExited) {
            throw "The process exited during startup with code $($process.ExitCode)."
        }
        if ($process.MainWindowHandle -ne 0) {
            return $process.MainWindowHandle
        }
        Start-Sleep -Milliseconds 500
    }
    throw "No main window appeared within $timeoutSeconds seconds."
}

$arguments = @('-workdir', "`"$WorkDir`"", '-noupdate')
$process = Start-Process -FilePath $Exe -ArgumentList $arguments -PassThru
try {
    $handle = Wait-Window $process $StartupSeconds
    Start-Sleep -Seconds 3
    $process.Refresh()
    if ($process.HasExited) {
        throw 'The process exited after the window appeared.'
    }
    Write-Host "Window handle:  $handle"
    Write-Host "Working folder: $WorkDir"

    if ($Screenshot) {
        [BeyGramWindow]::SetForegroundWindow($handle) | Out-Null
        Start-Sleep -Milliseconds 700
        $rect = New-Object BeyGramWindow+RECT
        if ([BeyGramWindow]::GetWindowRect($handle, [ref]$rect)) {
            Add-Type -AssemblyName System.Drawing
            $width = $rect.Right - $rect.Left
            $height = $rect.Bottom - $rect.Top
            $bmp = New-Object System.Drawing.Bitmap $width, $height
            $graphics = [System.Drawing.Graphics]::FromImage($bmp)
            $graphics.CopyFromScreen($rect.Left, $rect.Top, 0, 0, $bmp.Size)
            $bmp.Save($Screenshot, [System.Drawing.Imaging.ImageFormat]::Png)
            $graphics.Dispose()
            $bmp.Dispose()
            Write-Host "Screenshot:     $Screenshot"
        }
    }

    $second = Start-Process -FilePath $Exe -ArgumentList $arguments -PassThru
    Start-Sleep -Seconds 5
    $second.Refresh()
    $running = @(Get-Process -Name 'BeyGram' -ErrorAction SilentlyContinue)
    Write-Host "Instances after a second launch: $($running.Count)"
    if (-not $second.HasExited -and $running.Count -gt 1) {
        throw 'The second launch did not hand over to the running instance.'
    }
} finally {
    if (-not $process.HasExited) {
        $process.CloseMainWindow() | Out-Null
        if (-not $process.WaitForExit(15000)) {
            Stop-Process -Id $process.Id -Force
        }
    }
}

Write-Host 'Smoke test passed.'