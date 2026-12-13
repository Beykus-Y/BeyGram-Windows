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
    [switch]$OtaAcceptanceRelink,
    [switch]$OtaTestsOnly,
    [switch]$PrepareOnly,
    [switch]$WidgetHelperOnly
)

$ErrorActionPreference = 'Stop'

$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$buildPath = Split-Path -Parent $repo
$out = Join-Path $repo 'out'
$versionFile = Join-Path $repo 'Telegram\build\version'
$version = (Select-String -Path $versionFile -Pattern '^BeyGramVersion\s+(.+)$').Matches[0].Groups[1].Value.Trim()
$qtVersion = '6.12.0'
$env:QT = $qtVersion
$telemetryDir = if ($env:RUNNER_TEMP) {
    Join-Path $env:RUNNER_TEMP 'beygram-build-telemetry'
} else {
    Join-Path $out 'build-telemetry'
}
$telemetryPath = Join-Path $telemetryDir 'phases.jsonl'
$telemetryScript = Join-Path $PSScriptRoot 'telemetry.ps1'
if (-not (Test-Path -LiteralPath $telemetryScript -PathType Leaf)) {
    throw "Build telemetry helper was not found at $telemetryScript."
}
. $telemetryScript

if ($OtaTestsOnly -and -not $OtaVerification) { throw 'OTA component mode requires isolated verification.' }
if ($OtaVerification -and ($WidgetHelperOnly -or $PrepareOnly -or $env:GITHUB_JOB -cne 'ota-acceptance' -or $env:GITHUB_ACTIONS -cne 'true' -or
        $env:GITHUB_EVENT_NAME -cne 'pull_request' -or $env:GITHUB_REPOSITORY -cne 'Beykus-Y/BeyGram-Windows' -or
        -not $PortableOnly -or $UseTestCredentials -or $ApiId -or $ApiHash)) {
    throw 'OTA verification is isolated to the repository pull-request runner without production API credentials.'
}
if ($WidgetHelperOnly -and (-not $SkipDependencies -or $PrepareOnly -or $PortableOnly)) {
    throw 'WidgetHelperOnly is a non-distributable test and requires SkipDependencies.'
}
if ($OtaAcceptanceRelink -and (-not $OtaVerification -or $OtaTestsOnly -or $Fresh -or
        $Configuration -cne 'Release' -or -not $SkipDependencies -or $SkipPackage -or
        $env:BEYGRAM_OTA_BUILD -cnotmatch '^4[23]$' -or -not $env:RUNNER_TEMP)) {
    throw 'The no-PDB acceptance build requires the exact same-runner Release fixture.'
}
if (-not $OtaVerification) {
    . (Join-Path $PSScriptRoot 'build-credential-policy.ps1')
    Assert-BeyGramBuildCredentials -ApiId $ApiId -ApiHash $ApiHash `
        -UseTestCredentials:$UseTestCredentials -SkipPackage:$SkipPackage `
        -Hosted:($env:GITHUB_ACTIONS -ieq 'true') -NoApplication:($PrepareOnly -or $WidgetHelperOnly)
}

Write-BeygramTelemetry -Path $telemetryPath -Phase 'script:start'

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
Write-BeygramTelemetry -Path $telemetryPath -Phase 'source:ready'
if ($Fresh -and (Test-Path -LiteralPath $out)) {
    Remove-Item -Recurse -Force -LiteralPath $out
}

function Confirm-HostedTelegramCompileProfile {
    $project = Get-Content -Raw -LiteralPath (Join-Path $out 'Telegram\Telegram.vcxproj')
    if ($project -cnotmatch '<ForcedIncludeFiles>[^<]*stdafx\.h' -or
        $project -cmatch '<PrecompiledHeader>(Use|Create)</PrecompiledHeader>' -or
        $project -cnotmatch '<MultiProcessorCompilation>true</MultiProcessorCompilation>' -or
        $project -cnotmatch '<ProcessorNumber>1</ProcessorNumber>') {
        throw 'Unexpected app compiler profile: Telegram must use /FI stdafx, no PCH, and exactly /MP1.'
    }
    Write-Host 'Verified generated Telegram.vcxproj: /FI stdafx, no PCH, /MP1.'
}

function Invoke-BeygramStage {
    param(
        [Parameter(Mandatory = $true)][string]$Name,
        [Parameter(Mandatory = $true)][scriptblock]$Action
    )
    Write-BeygramTelemetry -Path $telemetryPath -Phase "${Name}:start"
    try {
        & $Action
        Write-BeygramTelemetry -Path $telemetryPath -Phase "${Name}:done"
    } catch {
        Write-BeygramTelemetry -Path $telemetryPath -Phase "${Name}:failed"
        throw
    }
}

function Invoke-RestrictedHostedStage {
    param(
        [Parameter(Mandatory = $true)][string]$Stage,
        [Parameter(Mandatory = $true)][string]$Command,
        [switch]$SampleCompile,
        [switch]$OtaTestLinkDetail
    )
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
    $compileStarted = [DateTime]::UtcNow
    $sampler = $null
    try {
        Set-Content -LiteralPath $script -Value $lines -Encoding ASCII
        if ($SampleCompile) {
            $sampler = Start-BeygramTelemetrySampler -TelemetryScript $telemetryScript `
                -Path $telemetryPath -StartedAt $compileStarted
        }
        Write-Host $Stage
        try {
            if ($OtaTestLinkDetail -and (-not $OtaVerification -or $ApiId -or $ApiHash)) {
                throw 'Link symbol diagnostics are restricted to the isolated, no-credentials OTA fixture.'
            }
            $result = Invoke-BeygramRestrictedCommand -BatchPath $script -OtaTestLinkDetail:$OtaTestLinkDetail
        } catch {
            throw "$Stage could not complete its native command."
        }
        Stop-BeygramTelemetrySampler $sampler
        $sampler = $null
        if ($SampleCompile) {
            Write-BeygramTelemetry -Path $telemetryPath -Phase 'compile:progress' `
                -StartedAt $compileStarted -Counters @{
                    output_lines     = $result.OutputLines
                    suppressed_lines = $result.OutputLines
                }
        }
        if ($result.ExitCode -ne 0) {
            throw "$Stage failed (exit $($result.ExitCode))."
        }
    } finally {
        Stop-BeygramTelemetrySampler $sampler
        Remove-Item -LiteralPath $script -Force -ErrorAction SilentlyContinue
    }
}

function Build-VerifiedWidgetHelper {
    param([switch]$RestrictedOutput)
    $command = '"{0}" --build "{1}" --config {2} --target TelegramWidgetHelper --parallel 1' -f $cmake, $out, $Configuration
    if ($RestrictedOutput) {
        Invoke-RestrictedHostedStage 'Compile and link the Windows x64 widget helper' $command
    } else {
        Invoke-InVsEnvironment 'Compile and link the Windows x64 widget helper' $command
    }
    $knownRelative = 'modules\x64\TelegramWidgetHelper.exe'
    $candidates = @(
        (Join-Path $out (Join-Path $Configuration $knownRelative)),
        (Join-Path $out $knownRelative)
    )
    $exe = $candidates | Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } | Select-Object -First 1
    if (-not $exe -or (Get-Item -LiteralPath $exe).Length -le 64) {
        throw 'The Windows x64 widget helper was not linked.'
    }
    # Require a real PE/AMD64 product, not just Cargo success or a stamp.
    $reader = [IO.BinaryReader]::new([IO.File]::OpenRead($exe))
    try {
        if ($reader.ReadUInt16() -ne 0x5a4d) { throw 'Widget helper is not a PE image.' }
        $reader.BaseStream.Position = 60
        $offset = $reader.ReadUInt32()
        if ($offset -lt 64 -or $offset -gt ($reader.BaseStream.Length - 6)) {
            throw 'Invalid widget helper PE header position.'
        }
        $reader.BaseStream.Position = $offset
        if ($reader.ReadUInt32() -ne 0x4550 -or $reader.ReadUInt16() -ne 0x8664) {
            throw 'Widget helper is not x86-64.'
        }
    } finally { $reader.Dispose() }
    Write-Host ('Verified actual TelegramWidgetHelper.exe: {0} bytes' -f (Get-Item -LiteralPath $exe).Length)
}

if ($WidgetHelperOnly) {
    # Never compile Telegram or package anything with this CMake test profile.
    $configureWidget = 'cd /d "{0}\Telegram" && call configure.bat x64 -D DESKTOP_APP_DISABLE_AUTOUPDATE=ON -D TDESKTOP_API_TEST=ON -DBEYGRAM_LIMIT_MSVC_PROCESSES=ON'
    Invoke-InVsEnvironment 'Configure the compile-only widget test' ($configureWidget -f $repo)
    Confirm-HostedTelegramCompileProfile
    Build-VerifiedWidgetHelper
    return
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
    # Keep MSBuild and CL from multiplying each other's workers on hosted Windows.
    $hostedCompile = $env:GITHUB_ACTIONS -ceq 'true'
    $jobs = if ($hostedCompile) { 1 } else { 3 }
    $compileLimit = if ($hostedCompile) { '-DBEYGRAM_LIMIT_MSVC_PROCESSES=ON' } else { '-DBEYGRAM_LIMIT_MSVC_PROCESSES=OFF' }
    $apiTest = if ($UseTestCredentials) { 'ON' } else { 'OFF' }
    $credentials = ('-D TDESKTOP_API_TEST={0} -D TDESKTOP_BUILD_UPDATE_TESTS=OFF -D "TDESKTOP_API_ID=%BEYGRAM_API_ID%" -D "TDESKTOP_API_HASH=%BEYGRAM_API_HASH%"' -f $apiTest)
    if ($OtaVerification) {
        if (-not $env:BEYGRAM_OTA_BUILD -or $env:BEYGRAM_OTA_CHANNEL -cne 'dev') {
            throw 'Isolated verification requires a numbered build and an ephemeral trust pin.'
        }
        $credentials = '-D TDESKTOP_API_TEST=ON -D TDESKTOP_BUILD_UPDATE_TESTS=ON'
    }
    $configure = 'cd /d "{0}\Telegram" && call configure.bat x64 -D DESKTOP_APP_DISABLE_AUTOUPDATE=ON {1} {2} {3}'
    # No MSBuild text log is produced in the credentialed job. Only the fixed
    # numeric telemetry file below is exported from this build.
    $compileCommand = '"{0}" --build "{1}" --config {2} --target Telegram --parallel {3}' -f $cmake, $out, $Configuration, $jobs
    if ($OtaAcceptanceRelink) {
        $ota += ' -D BEYGRAM_OTA_RELINK_PROFILE_PROBE=ON'
        $linkClockPath = Join-Path $env:RUNNER_TEMP ('beygram-ota-link-' + [guid]::NewGuid().ToString('N'))
        $clockTargets = Join-Path $PSScriptRoot 'ota-link-clock.targets'
        $compileCommand += ' -- /p:ForceImportAfterCppTargets="{0}" /p:BeyGramOtaClockPrefix="{1}" /p:BeyGramOtaClockTarget=Telegram' -f $clockTargets, $linkClockPath
    }
    Invoke-BeygramStage 'configure' {
        if ($hostedCompile) {
            Invoke-RestrictedHostedStage 'Configure Windows x64' ($configure -f $repo, $credentials, $ota, $compileLimit)
        } else {
            Invoke-InVsEnvironment 'Configure Windows x64' ($configure -f $repo, $credentials, $ota, $compileLimit) -SuppressOutput
        }
    }
    if ($OtaAcceptanceRelink) {
        [xml]$otaProject = Get-Content -Raw -LiteralPath (Join-Path $out 'Telegram\Telegram.vcxproj')
        $otaProfile = @($otaProject.SelectNodes("//*[local-name()='ItemDefinitionGroup'][contains(@Condition, 'Release|x64')]"))
        if ($otaProfile.Count -ne 1 -or
                $otaProfile[0].SelectSingleNode("*[local-name()='ClCompile']/*[local-name()='DebugInformationFormat']/text()[. != 'None']") -or
                -not $otaProfile[0].SelectSingleNode("*[local-name()='Link']/*[local-name()='GenerateDebugInformation']/text()[. = 'false']") -or
                -not $otaProfile[0].SelectSingleNode("*[local-name()='Link']/*[local-name()='OptimizeReferences']/text()[. = 'true']") -or
                -not $otaProfile[0].SelectSingleNode("*[local-name()='Link']/*[local-name()='EnableCOMDATFolding']/text()[. = 'false']")) {
            throw 'The actual Telegram Release project did not select the reviewed no-PDB profile.'
        }
    }
    if ($OtaVerification) {
        Invoke-InVsEnvironment 'Compile the Windows OTA contract and archive tests' ('"{0}" --build "{1}" --config {2} --target test_beygram_ota_contract test_beygram_ota_archive --parallel {3}' -f $cmake, $out, $Configuration, $jobs)
        foreach ($target in 'test_beygram_ota_contract.exe', 'test_beygram_ota_archive.exe') {
            $test = Get-ChildItem -LiteralPath $out -Recurse -Filter $target -File |
                Where-Object { $_.Directory.Name -in 'Release','out' } | Select-Object -First 1
            if (-not $test) { throw "Missing $target." }
            & $test.FullName
            if ($LASTEXITCODE -ne 0) { throw "$target failed." }
            Write-Output "PASS: $target"
        }
    }
    if ($hostedCompile) {
        Invoke-BeygramStage 'widget' {
            Confirm-HostedTelegramCompileProfile
            Build-VerifiedWidgetHelper -RestrictedOutput
        }
        if ($OtaTestsOnly) { return }
        Invoke-BeygramStage 'compile' {
            $appCompileAt = [DateTime]::UtcNow
            try {
                Invoke-RestrictedHostedStage 'Compile Windows x64' $compileCommand -SampleCompile -OtaTestLinkDetail:$OtaVerification
                if ($OtaAcceptanceRelink) {
                    $linkStart = [long](Get-Content -LiteralPath "$linkClockPath.start" -Raw).Trim([char]0xfeff).Trim()
                    $linkEnd = [long](Get-Content -LiteralPath "$linkClockPath.end" -Raw).Trim([char]0xfeff).Trim()
                    $compileEnd = [DateTime]::UtcNow.Ticks
                    $objects = @(Get-ChildItem -LiteralPath (Join-Path $out 'Telegram\Telegram.dir\Release') -Filter '*.obj' -Recurse -File |
                        Where-Object { $_.LastWriteTimeUtc -ge $appCompileAt })
                    $otaObjectCount = @($objects | Where-Object Name -CEQ 'beygram_ota_win.obj').Count
                    if ($linkStart -lt $appCompileAt.Ticks -or $linkEnd -le $linkStart -or
                            $linkEnd -gt $compileEnd -or $otaObjectCount -ne 1 -or $objects.Count -lt 1) {
                        throw 'The actual Telegram build did not produce bounded link evidence and a recompiled OTA runtime object.'
                    }
                    $numbers = [ordered]@{
                        schema = 1; build = [int]$env:BEYGRAM_OTA_BUILD;
                        telegram_objects_written = $objects.Count;
                        compile_and_link_ms = [long](($compileEnd - $appCompileAt.Ticks) / 10000);
                        telegram_link_start_offset_ms = [long](($linkStart - $appCompileAt.Ticks) / 10000);
                        telegram_link_end_offset_ms = [long](($linkEnd - $appCompileAt.Ticks) / 10000)
                    }
                    Write-Host ('BEYGRAM_OTA_APP_BUILD_EVIDENCE ' + ($numbers | ConvertTo-Json -Compress))
                }
            } finally {
                if ($OtaAcceptanceRelink) {
                    Remove-Item -LiteralPath "$linkClockPath.start","$linkClockPath.end" -Force -ErrorAction SilentlyContinue
                }
            }
        }
    } else {
        Invoke-BeygramStage 'compile' {
            Invoke-InVsEnvironment 'Compile Windows x64' $compileCommand
        }
    }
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
    Write-BeygramTelemetry -Path $telemetryPath -Phase 'package:skipped'
    return
}
Write-BeygramTelemetry -Path $telemetryPath -Phase 'package:start'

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
Write-BeygramTelemetry -Path $telemetryPath -Phase 'package:portable-done'
if ($PortableOnly) {
    Write-BeygramTelemetry -Path $telemetryPath -Phase 'build:done'
    return
}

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
Write-BeygramTelemetry -Path $telemetryPath -Phase 'build:done'
