<#
.SYNOPSIS
Packages optional runtime components (Mihomo v1.19.35 MIT) into a built
BeyGram portable directory with SHA-256 verification and license notices.

Note:
- FFmpeg (libavformat/libavcodec/libswresample) is statically linked into BeyGram.exe.
- On-device speech recognition uses Telegram Desktop's built-in `speech/` store.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$TargetPortableDir,

    [string]$MihomoExePath = "",
    [string]$ExpectedMihomoSha256 = ""
)

$ErrorActionPreference = 'Stop'

if (-not (Test-Path $TargetPortableDir)) {
    throw "Target directory does not exist: $TargetPortableDir"
}

$mihomoDir = Join-Path $TargetPortableDir 'tdata\mihomo'
New-Item -ItemType Directory -Path $mihomoDir -Force | Out-Null

if (-not [string]::IsNullOrWhiteSpace($MihomoExePath)) {
    if (-not (Test-Path $MihomoExePath)) {
        throw "Mihomo binary not found: $MihomoExePath"
    }
    if (-not [string]::IsNullOrWhiteSpace($ExpectedMihomoSha256)) {
        $actual = (Get-FileHash -Path $MihomoExePath -Algorithm SHA256).Hash.ToLowerInvariant()
        if ($actual -ne $ExpectedMihomoSha256.Trim().ToLowerInvariant()) {
            throw "Mihomo SHA-256 mismatch! Expected $ExpectedMihomoSha256, got $actual"
        }
    }
    Copy-Item -Path $MihomoExePath -Destination (Join-Path $mihomoDir 'mihomo.exe') -Force
    Write-Output "Packaged mihomo.exe into $mihomoDir"
} else {
    Write-Output "No -MihomoExePath supplied; created empty $mihomoDir (user can download/update via BeyGram Network)."
}

$noticePath = Join-Path $TargetPortableDir 'THIRD_PARTY_NOTICES_BEYGRAM.txt'
$notice = @"
BeyGram Windows 2.0 - Runtime Third-Party Notices
=================================================

1. MetaCubeX/mihomo (optional built-in proxy core: tdata/mihomo/mihomo.exe)
   License: MIT License (https://github.com/MetaCubeX/mihomo/blob/Meta/LICENSE)

2. FFmpeg (audio/video decoding & video-note encoding)
   Statically linked per Telegram Desktop upstream GPLv3/LGPL configuration.

3. Telegram Desktop On-Device Speech Recognition (`speech/`)
   Built-in Telegram Desktop speech recognition subsystem.
"@
Set-Content -Path $noticePath -Value $notice -Encoding UTF8
Write-Output "Wrote $noticePath"
