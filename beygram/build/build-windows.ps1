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
    [switch]$Fresh,
    [switch]$PortableOnly,
    [switch]$OtaVerification,
    [switch]$PrepareOnly
)

$ErrorActionPreference = 'Stop'

$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$buildPath = Split-Path -Parent $repo
$out = Join-Path $repo 'out'
$versionFile = Join-Path $repo 'Telegram\build\version'
$version = (Select-String -Path $versionFile -Pattern '^BeyGramVersion\s+(.+)$').Matches[0].Groups[1].Value.Trim()
$qtVersion = '6.12.0'
$env:QT = $qtVersion

if ($OtaVerification -and ($env:GITHUB_ACTIONS -cne 'true' -or
        $env:GITHUB_EVENT_NAME -cne 'pull_request' -or $env:GITHUB_REPOSITORY -cne 'Beykus-Y/BeyGram-Windows' -or
        -not $PortableOnly -or $UseTestCredentials -or $ApiId -or $ApiHash)) {
    throw 'OTA verification is isolated to the repository pull-request runner without production API credentials.'
}
if ($UseTestCredentials -and $env:GITHUB_ACTIONS -eq 'true') {
    throw 'Test credentials cannot be used in a distributable CI build.'
}
if ($UseTestCredentials) {
    $ApiId = '17349'
    $ApiHash = '344583e45741c457fe1862106095a5eb'
}
if (-not $PrepareOnly -and -not $OtaVerification -and ($ApiId -cnotmatch '^[1-9]\d{0,9}$' -or $ApiHash -cnotmatch '^[0-9a-fA-F]{32}$')) {
    throw 'Telegram API credentials are missing. Pass -ApiId/-ApiHash, set BEYGRAM_API_ID/BEYGRAM_API_HASH, or use -UseTestCredentials for a local test build.'
}

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path $vswhere)) {
    throw "vswhere.exe was not found; Visual Studio is required."
}
$vsPath = & $vswhere -latest -products "*" -version "[18.0,19.0)" -requires Microsoft.VisualStudio.Component.Windows11SDK.26100 -property installationPath
if (-not $vsPath) {
    throw 'Visual Studio with the C++ x64 toolset was not found.'
}
$vcvars = Join-Path $vsPath 'VC\Auxiliary\Build\vcvars64.bat'
if (-not (Test-Path $vcvars)) {
    throw "vcvars64.bat was not found in $vsPath"
}

$qtDir = Join-Path $buildPath "Libraries\win64\Qt-$qtVersion"
$cmake = (Get-Command cmake.exe -ErrorAction Stop).Source

function Invoke-InVsEnvironment {
    param([string]$Stage, [string]$Command, [switch]$SuppressOutput)
    $script = Join-Path ([System.IO.Path]::GetTempPath()) ("beygram-build-" + [guid]::NewGuid().ToString('N') + ".cmd")
    $quote = [char]34
    $lines = @(
        '@echo off',
        ('call {0}{1}{0} -vcvars_ver=14.44 10.0.26100.0 || exit /b 1' -f $quote, $vcvars),
        'if not "%VCToolsVersion:~0,5%"=="14.44" exit /b 1',
        'if not "%WindowsSDKVersion:~0,12%"=="10.0.26100.0" exit /b 1',
        $Command,
        'exit /b %errorlevel%'
    )
    try {
        Set-Content -LiteralPath $script -Value $lines -Encoding ASCII
        Write-Host $Stage
        # The upstream configure wrapper can print the API arguments on failure.
        if ($SuppressOutput) {
            & cmd.exe /d /c $script 2>&1 | ForEach-Object {
                ("$_").Replace($ApiId, '[api id]').Replace($ApiHash, '[api hash]') | Write-Host
            }
        }
        elseif ($OtaVerification) {
            # Very large hosted Windows jobs can outgrow log readers. Keep
            # actual errors discoverable without reprinting a raw compiler log.
            $notes = [System.Collections.Generic.List[string]]::new()
            & cmd.exe /d /c $script 2>&1 | ForEach-Object {
                $line = "$_"
                $line | Write-Host
                if ($notes.Count -lt 8 -and $line -match '(error (C[0-9]+|LNK[0-9]+|MSB[0-9]+)|CMake Error|system returned code)' -and
                        $line -notmatch 'api.?hash|api.?id|token|password|credential|ghs_|ghp_|-----BEGIN|secret') {
                    $notes.Add($line.Substring(0, [Math]::Min(400, $line.Length)))
                }
            }
            $compileExit = $LASTEXITCODE
            if ($compileExit -ne 0) {
                foreach ($note in $notes) {
                    Write-Host ('::error::' + $note.Replace('%', '%25').Replace("`r", '%0D').Replace("`n", '%0A'))
                }
                throw "$Stage failed (exit $compileExit)."
            }
        }
        else { & cmd.exe /d /c $script }
        if ($LASTEXITCODE -ne 0) { throw "$Stage failed (exit $LASTEXITCODE)." }
    } finally {
        Remove-Item -LiteralPath $script -Force -ErrorAction SilentlyContinue
    }
}

if (-not $SkipDependencies) {
    $profile = if ($Configuration -eq 'Debug') { 'skip-release silent' } else { 'silent' }
    $previousDumpSyms = $env:SKIP_DUMPSYMS
    try {
        # The portable CI package uses the Breakpad client libraries, not its
        # developer symbol converter, which needs an additional legacy ATL kit.
        if ($env:GITHUB_ACTIONS -ceq 'true') {
            $env:SKIP_DUMPSYMS = '1'
        }
        Invoke-InVsEnvironment 'Prepare native dependencies' ('call "{0}\Telegram\build\prepare\win.bat" {1}' -f $repo, $profile)
    } finally {
        $env:SKIP_DUMPSYMS = $previousDumpSyms
    }
}
if (-not (Test-Path (Join-Path $qtDir 'lib\cmake\Qt6'))) {
    throw "Prepared Qt $qtVersion is missing at $qtDir."
}
if ($PrepareOnly) { return }
if ($Fresh -and (Test-Path -LiteralPath $out)) {
    Remove-Item -Recurse -Force -LiteralPath $out
}

$oldId, $oldHash, $oldOtaVersion = $env:BEYGRAM_API_ID, $env:BEYGRAM_API_HASH, $env:BEYGRAM_OTA_VERSION
try {
    $env:BEYGRAM_API_ID = $ApiId
    $env:BEYGRAM_API_HASH = $ApiHash
    $ota = '-D BEYGRAM_OTA_BUILD=0 -D BEYGRAM_OTA_CHANNEL= -D BEYGRAM_OTA_VERSION= -D BEYGRAM_OTA_PUBLIC_KEY_FILE='
    if ($env:BEYGRAM_OTA_CHANNEL) {
        if ($env:BEYGRAM_OTA_CHANNEL -cne 'dev' -or $env:BEYGRAM_OTA_BUILD -cnotmatch '^[1-9]\d{0,9}$' -or
            -not (Test-Path -LiteralPath $env:BEYGRAM_OTA_PUBLIC_KEY_FILE -PathType Leaf)) {
            throw 'Invalid or missing DEV OTA build configuration.'
        }
        $integration = Join-Path $repo 'Telegram\cmake\beygram_ota.cmake'
        if (-not (Test-Path -LiteralPath $integration -PathType Leaf)) {
            throw 'This revision does not have a DEV OTA client trust pin.'
        }
        $env:BEYGRAM_OTA_VERSION = $version
        $ota = '-D "BEYGRAM_OTA_BUILD=%BEYGRAM_OTA_BUILD%" -D "BEYGRAM_OTA_CHANNEL=%BEYGRAM_OTA_CHANNEL%" -D "BEYGRAM_OTA_VERSION=%BEYGRAM_OTA_VERSION%" -D "BEYGRAM_OTA_PUBLIC_KEY_FILE=%BEYGRAM_OTA_PUBLIC_KEY_FILE%"'
    }
    $credentials = '-D TDESKTOP_API_TEST=OFF -D TDESKTOP_BUILD_UPDATE_TESTS=OFF -D "TDESKTOP_API_ID=%BEYGRAM_API_ID%" -D "TDESKTOP_API_HASH=%BEYGRAM_API_HASH%"'
    # Keep MSBuild and CL from multiplying each other's workers on hosted Windows.
    $hostedCompile = $env:GITHUB_ACTIONS -ceq 'true'
    $jobs = if ($hostedCompile) { 1 } else { 3 }
    $compileLimit = if ($hostedCompile) { '-DBEYGRAM_LIMIT_MSVC_PROCESSES=ON' } else { '-DBEYGRAM_LIMIT_MSVC_PROCESSES=OFF' }
    $testTargets = ''
    if ($OtaVerification) {
        if (-not $env:BEYGRAM_OTA_BUILD -or $env:BEYGRAM_OTA_CHANNEL -cne 'dev') {
            throw 'Isolated verification requires a numbered build and an ephemeral trust pin.'
        }
        $credentials = '-D TDESKTOP_API_TEST=ON -D TDESKTOP_BUILD_UPDATE_TESTS=ON'
        $testTargets = ' test_beygram_ota_contract test_beygram_ota_archive'
    }
    $configure = 'cd /d "{0}\Telegram" && call configure.bat x64 -D DESKTOP_APP_DISABLE_AUTOUPDATE=ON {1} {2} {3}'
    if ($OtaVerification) {
        Invoke-InVsEnvironment 'Configure isolated OTA verification' ($configure -f $repo, $credentials, $ota, $compileLimit)
    } else {
        Invoke-InVsEnvironment 'Configure Windows x64' ($configure -f $repo, $credentials, $ota, $compileLimit) -SuppressOutput
    }
    Invoke-InVsEnvironment 'Compile Windows x64' ('"{0}" --build "{1}" --config {2} --target Telegram{3} --parallel {4}' -f $cmake, $out, $Configuration, $testTargets, $jobs)
} finally {
    $env:BEYGRAM_API_ID = $oldId
    $env:BEYGRAM_API_HASH = $oldHash
    $env:BEYGRAM_OTA_VERSION = $oldOtaVersion
}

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
Copy-Item -LiteralPath $exe -Destination (Join-Path $dist 'BeyGram.exe')
Copy-Item (Join-Path $repo 'LICENSE') $dist
Copy-Item (Join-Path $repo 'LEGAL') $dist

$compiled = Split-Path -Parent $exe
# Match the pinned upstream x64 portable layout. ANGLE expects its bundled
# D3D compiler at this exact path; a system copy is not part of this package.
foreach ($module in @('modules\x64\TelegramWidgetHelper.exe', 'modules\x64\d3d\d3dcompiler_47.dll')) {
    $from = Join-Path $compiled $module
    $to = Join-Path $dist $module
    if (-not (Test-Path -LiteralPath $from -PathType Leaf)) {
        throw "The required x64 runtime module was not produced: $module"
    }
    New-Item -ItemType Directory -Force (Split-Path -Parent $to) | Out-Null
    Copy-Item -LiteralPath $from -Destination $to
}
Get-ChildItem -LiteralPath $compiled -Filter '*.dll' -File | Copy-Item -Destination $dist

$windeployqt = Join-Path $qtDir 'bin\windeployqt.exe'
$qtShared = Join-Path $qtDir 'bin\Qt6Core.dll'
if ((Test-Path $windeployqt) -and (Test-Path $qtShared)) {
    $deployConfig = if ($Configuration -eq 'Debug') { '--debug' } else { '--release' }
    & $windeployqt $deployConfig --no-translations --compiler-runtime --dir $dist (Join-Path $dist 'BeyGram.exe')
    if ($LASTEXITCODE -ne 0) { throw 'windeployqt failed.' }
} else {
    Write-Host 'Qt is linked statically; no runtime deployment needed.'
}

$source = git -C $repo rev-parse HEAD
if ($LASTEXITCODE -ne 0 -or $source -cnotmatch '^[0-9a-f]{40}$') { throw 'Missing package source revision.' }
[ordered]@{
    build = if ($OtaVerification) { [long]$env:BEYGRAM_OTA_BUILD } elseif ($env:GITHUB_RUN_NUMBER) { [long]$env:GITHUB_RUN_NUMBER } else { 0 }
    channel = if ($OtaVerification -or $env:GITHUB_REF -ceq 'refs/heads/DEV') { 'dev' } else { 'local' }
    version = $version
    source_sha = $source
} | ConvertTo-Json -Compress | Set-Content -LiteralPath (Join-Path $dist 'beygram-build.json') -Encoding utf8NoBOM

$portable = Join-Path $repo 'dist\BeyGram-win64-portable.zip'
Compress-Archive -Path (Join-Path $dist '*') -DestinationPath $portable -Force
Write-Host "Portable build: $portable"
if ($PortableOnly) { return }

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