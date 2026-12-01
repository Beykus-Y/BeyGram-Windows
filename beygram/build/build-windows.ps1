# Builds BeyGram Desktop for Windows x64.
#
# The repository is expected at <BuildPath>\tdesktop with the upstream
# dependency layout:
#
#   <BuildPath>\tdesktop      this repository
#   <BuildPath>\Libraries     prepared libraries (Libraries\win64\Qt-6.12.0)
#   <BuildPath>\ThirdParty    prepared build tools
#
# Telegram API credentials are supplied with -ApiId / -ApiHash, through the
# BEYGRAM_API_ID / BEYGRAM_API_HASH environment variables, or with
# -UseTestCredentials for a local build on the documented test credentials.

[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release', 'RelWithDebInfo', 'MinSizeRel')]
    [string]$Configuration = 'Release',

    [string]$ApiId = $env:BEYGRAM_API_ID,
    [string]$ApiHash = $env:BEYGRAM_API_HASH,
    [switch]$UseTestCredentials,

    [switch]$SkipDependencies,
    [switch]$SkipPackage,
    [switch]$Fresh
)

$ErrorActionPreference = 'Stop'

$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$buildPath = Split-Path -Parent $repo
$out = Join-Path $repo 'out'
$versionFile = Join-Path $repo 'Telegram\build\version'
$version = (Select-String -Path $versionFile -Pattern '^BeyGramVersion\s+(.+)$').Matches[0].Groups[1].Value.Trim()
$qtVersion = '6.12.0'
$env:QT = $qtVersion

if ($UseTestCredentials) {
    $ApiId = '17349'
    $ApiHash = '344583e45741c457fe1862106095a5eb'
}
if (-not $ApiId -or -not $ApiHash) {
    throw 'Telegram API credentials are missing. Pass -ApiId/-ApiHash, set BEYGRAM_API_ID/BEYGRAM_API_HASH, or use -UseTestCredentials for a local test build.'
}

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path $vswhere)) {
    throw "vswhere.exe was not found; Visual Studio is required."
}
$vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vsPath) {
    throw 'Visual Studio with the C++ x64 toolset was not found.'
}
$vcvars = Join-Path $vsPath 'VC\Auxiliary\Build\vcvars64.bat'
if (-not (Test-Path $vcvars)) {
    throw "vcvars64.bat was not found in $vsPath"
}

$ninja = (Get-Command ninja.exe -ErrorAction SilentlyContinue).Source
if (-not $ninja) {
    $candidate = Join-Path $vsPath 'Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe'
    if (Test-Path $candidate) {
        $ninja = $candidate
    }
}
if (-not $ninja) {
    $candidate = & python -c "import ninja, os; print(os.path.join(ninja.BIN_DIR, 'ninja.exe'))" 2>$null
    if ($candidate -and (Test-Path $candidate)) {
        $ninja = $candidate
    }
}

$qtDir = Join-Path $buildPath "Libraries\win64\Qt-$qtVersion"
if (-not (Test-Path (Join-Path $qtDir 'lib\cmake\Qt6'))) {
    throw "Qt $qtVersion was not found at $qtDir. Run Telegram\build\prepare\win.bat first."
}

$cmake = (Get-Command cmake.exe -ErrorAction SilentlyContinue).Source
if (-not $cmake) {
    $candidate = Join-Path $vsPath 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
    if (Test-Path $candidate) {
        $cmake = $candidate
    }
}
if (-not $cmake) {
    $candidate = & python -c "import cmake, os; print(os.path.join(cmake.CMAKE_BIN_DIR, 'cmake.exe'))" 2>$null
    if ($candidate -and (Test-Path $candidate)) {
        $cmake = $candidate
    }
}
if (-not $cmake) {
    throw 'cmake.exe was not found in PATH, Visual Studio or the cmake pip package.'
}

function Invoke-InVsEnvironment {
    param([string]$Command)
    $script = Join-Path ([System.IO.Path]::GetTempPath()) ("beygram-build-" + [guid]::NewGuid().ToString('N') + ".cmd")
    $lines = @(
        '@echo off',
        "call `"$vcvars`" -vcvars_ver=14.44 >nul 2>&1",
        "if errorlevel 1 call `"$vcvars`" >nul",
        $Command,
        'exit /b %errorlevel%'
    )
    Set-Content -Path $script -Value $lines -Encoding ASCII
    Write-Host "> $Command"
    & cmd.exe /d /c $script
    $code = $LASTEXITCODE
    Remove-Item $script -Force
    if ($code -ne 0) {
        throw "Command failed with exit code ${code}: $Command"
    }
}

if (-not $SkipDependencies) {
    Write-Host 'Preparing third-party dependencies (this takes a while)...'
    Invoke-InVsEnvironment "cd /d `"$repo`" && python Telegram\build\prepare\prepare.py silent"
}

if ($Fresh -and (Test-Path $out)) {
    Write-Host "Removing $out"
    Remove-Item -Recurse -Force $out
}

$generator = if ($ninja) { "Ninja Multi-Config" } else { 'Visual Studio 17 2022' }
$configure = @(
    "-S `"$repo`"",
    "-B `"$out`"",
    "-G `"$generator`"",
    "-DCMAKE_PREFIX_PATH=`"$qtDir`"",
    "-DDESKTOP_APP_DISABLE_AUTOUPDATE=ON",
    "-DTDESKTOP_API_ID=$ApiId",
    "-DTDESKTOP_API_HASH=$ApiHash"
)
if ($ninja) {
    $configure += "-DCMAKE_MAKE_PROGRAM=`"$ninja`""
}
$configureCommand = "`"$cmake`" " + ($configure -join ' ')
Invoke-InVsEnvironment $configureCommand
Invoke-InVsEnvironment "`"$cmake`" --build `"$out`" --config $Configuration --target Telegram --parallel"

$exe = Join-Path $out "BeyGram.exe"
$exeConfig = Join-Path $out "$Configuration\BeyGram.exe"
if (Test-Path $exeConfig) {
    $exe = $exeConfig
}
if (-not (Test-Path $exe)) {
    throw "BeyGram.exe was not produced (looked for $exe and $exeConfig)."
}
Write-Host "Built: $exe"

if ($SkipPackage) {
    return
}

$dist = Join-Path $repo "dist\BeyGram-$version-win64"
if (Test-Path $dist) {
    Remove-Item -Recurse -Force $dist
}
New-Item -ItemType Directory -Force $dist | Out-Null
Copy-Item $exe (Join-Path $dist 'BeyGram.exe')
Copy-Item (Join-Path $repo 'LICENSE') $dist
Copy-Item (Join-Path $repo 'LEGAL') $dist

$modules = Join-Path $out "$Configuration\modules"
if (Test-Path $modules) {
    Copy-Item $modules (Join-Path $dist 'modules') -Recurse
}

$windeployqt = Join-Path $qtDir 'bin\windeployqt.exe'
$qtShared = Join-Path $qtDir 'bin\Qt6Core.dll'
if ((Test-Path $windeployqt) -and (Test-Path $qtShared)) {
    $deployConfig = if ($Configuration -eq 'Debug') { '--debug' } else { '--release' }
    & $windeployqt $deployConfig --no-translations --compiler-runtime --dir $dist (Join-Path $dist 'BeyGram.exe')
} else {
    Write-Host 'Qt is linked statically; no runtime deployment needed.'
}

$updater = Join-Path $out "$Configuration\Updater.exe"
if (Test-Path $updater) {
    Copy-Item $updater $dist
}

$portable = Join-Path $repo "dist\BeyGram-$version-win64-portable.zip"
if (Test-Path $portable) {
    Remove-Item -Force $portable
}
Compress-Archive -Path (Join-Path $dist '*') -DestinationPath $portable
Write-Host "Portable build: $portable"

$iscc = (Get-Command iscc.exe -ErrorAction SilentlyContinue).Source
if (-not $iscc) {
    $candidates = @(
        (Join-Path ${env:ProgramFiles(x86)} 'Inno Setup 6\ISCC.exe'),
        (Join-Path $env:LOCALAPPDATA 'Programs\Inno Setup 6\ISCC.exe')
    )
    foreach ($candidate in $candidates) {
        if (Test-Path $candidate) {
            $iscc = $candidate
            break
        }
    }
}
if ($iscc) {
    $setupName = "beygram-x64-$version"
    & $iscc "/dMyAppVersion=$version" "/dMyAppVersionZero=$version" "/dMyAppVersionFull=$version" "/dReleasePath=$dist" "/dMyBuildTarget=win64" "/dMyOutputBaseFilename=$setupName" (Join-Path $repo 'Telegram\build\setup.iss')
    if ($LASTEXITCODE -ne 0) {
        throw 'Inno Setup failed.'
    }
    Write-Host "Installer: $(Join-Path $dist "$setupName.exe")"
} else {
    Write-Host 'Inno Setup was not found; skipping the installer.'
}