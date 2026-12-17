<#
.SYNOPSIS
Reproducible incremental build script for BeyGram Windows 2.0.
Enforces strict resource limits (CPU, RAM, BelowNormal) via beygram\build\run-capped-build.ps1,
disables global vcpkg MSBuild injection (/p:VcpkgEnabled=false), and never cleans caches/.obj.
#>
[CmdletBinding()]
param(
    [string]$CompileRoot = 'D:\Agents\Beygram_Desktop_Compile',
    [string]$RepoRoot = (Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $PSScriptRoot))),
    [string]$EnvFile = 'D:\Agents\Beygram_Desktop\.env',

    [ValidateSet('Release', 'RelWithDebInfo', 'Debug')]
    [string]$Configuration = 'Release',
    [int]$MaxCpus = 10,
    [int]$MaxMemoryGb = 14,
    [int]$MsbuildMaxCpuCount = 1,
    [int]$ClMpCount = 2,
    [switch]$SkipConfigure,
    [switch]$SkipPackage
)

$ErrorActionPreference = 'Stop'

$cappedRunner = Join-Path $RepoRoot 'beygram\build\run-capped-build.ps1'
$prepareRunner = Join-Path $PSScriptRoot 'run_prepare_stage.cmd'
$serialTargets = Join-Path $PSScriptRoot 'serial-cl.targets'
$logsDir = Join-Path $CompileRoot 'Logs'
$artifactsDir = Join-Path $CompileRoot 'Artifacts'
$buildDir = Join-Path $CompileRoot 'Build'
$libsWin64 = Join-Path $CompileRoot 'Libraries\win64'
$timestamp = Get-Date -Format 'yyyyMMdd-HHmmss'

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vsPath = & $vswhere -latest -prerelease -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath | Select-Object -First 1
if (-not $vsPath) { throw 'Visual Studio C++ x64 toolset not found.' }
$vcvars = Join-Path $vsPath 'VC\Auxiliary\Build\vcvars64.bat'
$cmakeBin = Join-Path $vsPath 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin'
$cmakeExe = Join-Path $cmakeBin 'cmake.exe'
$dumpbin = Get-ChildItem (Join-Path $vsPath 'VC\Tools\MSVC') -Recurse -Filter 'dumpbin.exe' -ErrorAction SilentlyContinue |
    Where-Object { $_.FullName -match 'Hostx64\\x64' } | Select-Object -First 1 -ExpandProperty FullName

foreach ($dir in @($logsDir, $artifactsDir, $buildDir)) {
    if (-not (Test-Path -LiteralPath $dir)) {
        New-Item -ItemType Directory -Path $dir -Force | Out-Null
    }
}

$repoParent = Split-Path -Parent $RepoRoot
$junctions = @(
    @{ Link = (Join-Path $repoParent 'Libraries'); Target = (Join-Path $CompileRoot 'Libraries') },
    @{ Link = (Join-Path $repoParent 'ThirdParty'); Target = (Join-Path $CompileRoot 'ThirdParty') },
    @{ Link = (Join-Path $RepoRoot 'out'); Target = $buildDir }
)
foreach ($j in $junctions) {
    if (-not (Test-Path -LiteralPath $j.Link)) {
        cmd /c mklink /J "`"$($j.Link)`"" "`"$($j.Target)`"" | Out-Null
        if ($LASTEXITCODE -ne 0) { throw "Failed to create junction $($j.Link) -> $($j.Target)" }
    }
}

$depChecks = @(
    @{ Stage = 'patches'; Path = (Join-Path $libsWin64 'patches\qtbase_6.12.1') },
    @{ Stage = 'qt6_windows7'; Path = (Join-Path $libsWin64 'qt6_windows7') },
    @{ Stage = 'qt_6.12.1'; Path = (Join-Path $libsWin64 'Qt-6.12.1\lib\cmake\Qt6\Qt6Config.cmake') },
    @{ Stage = 'tg_owt'; Path = (Join-Path $libsWin64 "tg_owt\out\$Configuration\tg_owt.lib") },
    @{ Stage = 'tde2e'; Path = (Join-Path $libsWin64 "tde2e\out\$Configuration\tde2e\$Configuration\tde2e.lib") },
    @{ Stage = 'tdesktop_rust'; Path = (Join-Path $libsWin64 'tdesktop_rust\out\lib\tdesktop_rust.lib') },
    @{ Stage = 'ffmpeg'; Path = (Join-Path $libsWin64 'ffmpeg\libavcodec\avcodec.lib') },
    @{ Stage = 'openssl3'; Path = (Join-Path $libsWin64 'openssl3\out\libcrypto.lib') },
    @{ Stage = 'tg_angle'; Path = (Join-Path $libsWin64 'tg_angle\out\Release\tg_angle.lib') },
    @{ Stage = 'openal-soft'; Path = (Join-Path $libsWin64 'openal-soft') },
    @{ Stage = 'breakpad'; Path = (Join-Path $libsWin64 'breakpad') }
)

$missingStages = @()
foreach ($dep in $depChecks) {
    if (-not (Test-Path -LiteralPath $dep.Path)) {
        Write-Warning "Missing dependency for stage '$($dep.Stage)': $($dep.Path)"
        $missingStages += $dep.Stage
    }
}
if ($missingStages.Count -gt 0) {
    $stageArgs = 'silent ' + ($missingStages -join ' ')
    $depLog = Join-Path $logsDir "deps-$timestamp.log"
    $env:BEYGRAM_REPO_ROOT = $RepoRoot
    & $cappedRunner -MaxCpus $MaxCpus -MaxMemoryGb $MaxMemoryGb -CommandLine "`"`"$prepareRunner`" $stageArgs`"" | Tee-Object -FilePath $depLog
    if ($LASTEXITCODE -ne 0) { throw "Dependency restore failed. See $depLog" }
}

if (-not (Test-Path -LiteralPath $EnvFile -PathType Leaf)) {
    throw "Secrets file not found at $EnvFile"
}
$apiId = $null
$apiHash = $null
foreach ($line in (Get-Content -LiteralPath $EnvFile)) {
    $trimmed = $line.Trim()
    if (-not $trimmed -or $trimmed.StartsWith('#')) { continue }
    $idx = $trimmed.IndexOf('=')
    if ($idx -le 0) { continue }
    $k = $trimmed.Substring(0, $idx).Trim()
    $v = $trimmed.Substring($idx + 1).Trim().Trim('"').Trim("'")
    if ($k -eq 'api_id') { $apiId = $v }
    elseif ($k -eq 'api_hash') { $apiHash = $v }
}
if (-not $apiId -or -not $apiHash) { throw "api_id or api_hash missing in $EnvFile" }

$oldId, $oldHash = $env:BEYGRAM_API_ID, $env:BEYGRAM_API_HASH
try {
    $env:BEYGRAM_API_ID = $apiId
    $env:BEYGRAM_API_HASH = $apiHash

    $wvCache = Join-Path $env:USERPROFILE '.nuget\packages\microsoft.web.webview2\1.0.1901.177'
    $wvDest = Join-Path $buildDir 'packages\Microsoft.Web.WebView2'
    if ((Test-Path -LiteralPath $wvCache) -and -not (Test-Path -LiteralPath (Join-Path $wvDest 'build\native\x64\WebView2LoaderStatic.lib'))) {
        New-Item -ItemType Directory -Path $wvDest -Force | Out-Null
        robocopy $wvCache $wvDest /E /MT:4 /R:1 /W:1 /NFL /NDL /NP | Out-Null
    }

    if (-not $SkipConfigure) {
        $cfgCmd = Join-Path $CompileRoot 'Scripts\_run_configure.cmd'
        New-Item -ItemType Directory -Path (Split-Path -Parent $cfgCmd) -Force | Out-Null
        $cfgLines = @(
            '@echo off',
            'setlocal',
            'chcp 65001 > nul',
            ('call "{0}" -vcvars_ver=14.44 10.0.26100.0 || exit /b 1' -f $vcvars),
            ('set "PATH={0};%PATH%"' -f $cmakeBin),
            'set "QT=6.12.1"',
            ('cd /d "{0}\Telegram" || exit /b 1' -f $RepoRoot),
            'call configure.bat x64 -D DESKTOP_APP_DISABLE_AUTOUPDATE=ON -D TDESKTOP_API_TEST=OFF -D TDESKTOP_BUILD_UPDATE_TESTS=OFF -D BEYGRAM_LIMIT_MSVC_PROCESSES=OFF -D "TDESKTOP_API_ID=%BEYGRAM_API_ID%" -D "TDESKTOP_API_HASH=%BEYGRAM_API_HASH%"',
            'exit /b %errorlevel%'
        )
        Set-Content -LiteralPath $cfgCmd -Value $cfgLines -Encoding ASCII
        $cfgLog = Join-Path $logsDir "configure-$timestamp.log"
        $output = & $cappedRunner -MaxCpus $MaxCpus -MaxMemoryGb $MaxMemoryGb -CommandLine "`"`"$cfgCmd`"`"" 2>&1
        $ec = $LASTEXITCODE
        $masked = $output | ForEach-Object { ("$_").Replace($apiId, '[api_id]').Replace($apiHash, '[api_hash]') }
        $masked | Set-Content -LiteralPath $cfgLog -Encoding UTF8
        if ($ec -ne 0) { throw "CMake configure failed (exit $ec). See $cfgLog" }
    }

    $cmpCmd = Join-Path $CompileRoot 'Scripts\_run_compile.cmd'
    New-Item -ItemType Directory -Path (Split-Path -Parent $cmpCmd) -Force | Out-Null
    $cmpLines = @(
        '@echo off',
        'setlocal',
        'chcp 65001 > nul',
        ('call "{0}" -vcvars_ver=14.44 10.0.26100.0 || exit /b 1' -f $vcvars),
        ('set "PATH={0};%PATH%"' -f $cmakeBin),
        ('"{0}" --build "{1}" --config {2} --target TelegramWidgetHelper -- /m:{3} /p:CL_MPCount={4} /p:PreferredToolArchitecture=x64 /p:VcpkgEnabled=false /p:ForceImportAfterCppTargets="{5}" || exit /b %errorlevel%' -f $cmakeExe, $buildDir, $Configuration, $MsbuildMaxCpuCount, $ClMpCount, $serialTargets),
        ('"{0}" --build "{1}" --config {2} --target Telegram -- /m:{3} /p:CL_MPCount={4} /p:PreferredToolArchitecture=x64 /p:VcpkgEnabled=false /p:ForceImportAfterCppTargets="{5}"' -f $cmakeExe, $buildDir, $Configuration, $MsbuildMaxCpuCount, $ClMpCount, $serialTargets),
        'exit /b %errorlevel%'
    )
    Set-Content -LiteralPath $cmpCmd -Value $cmpLines -Encoding ASCII
    $cmpLog = Join-Path $logsDir "compile-$timestamp.log"
    & $cappedRunner -MaxCpus $MaxCpus -MaxMemoryGb $MaxMemoryGb -CommandLine "`"`"$cmpCmd`"`"" 2>&1 | Tee-Object -FilePath $cmpLog
    if ($LASTEXITCODE -ne 0) { throw "Compile/link failed. See $cmpLog" }
} finally {
    $env:BEYGRAM_API_ID = $oldId
    $env:BEYGRAM_API_HASH = $oldHash
}

$exe = Join-Path $buildDir "$Configuration\BeyGram.exe"
if (-not (Test-Path -LiteralPath $exe)) { $exe = Join-Path $buildDir 'BeyGram.exe' }
if (-not (Test-Path -LiteralPath $exe)) { throw "BeyGram.exe was not found in $buildDir" }

if ($dumpbin -and (Test-Path -LiteralPath $dumpbin)) {
    $depsOut = & $dumpbin /dependents $exe
    if ($depsOut -match '(?i)zlib1\.dll|vcruntime140') {
        throw "Unexpected dynamic DLL dependency detected in BeyGram.exe! Check VcpkgEnabled=false."
    }
}

if ($SkipPackage) { return }

$versionFile = Join-Path $RepoRoot 'Telegram\build\version'
$version = (Select-String -Path $versionFile -Pattern '^BeyGramVersion\s+(.+)$').Matches[0].Groups[1].Value.Trim()
$dist = Join-Path $artifactsDir "BeyGram-$version-win64"
if (Test-Path -LiteralPath $dist) { Remove-Item -Recurse -Force -LiteralPath $dist }
New-Item -ItemType Directory -Path $dist -Force | Out-Null

Copy-Item -LiteralPath $exe -Destination (Join-Path $dist 'BeyGram.exe')
Copy-Item -LiteralPath (Join-Path $RepoRoot 'LICENSE') -Destination $dist
Copy-Item -LiteralPath (Join-Path $RepoRoot 'LEGAL') -Destination $dist

$compiledDir = Split-Path -Parent $exe
foreach ($mod in @('modules\x64\TelegramWidgetHelper.exe', 'modules\x64\d3d\d3dcompiler_47.dll')) {
    $src = Join-Path $compiledDir $mod
    $dst = Join-Path $dist $mod
    if (-not (Test-Path -LiteralPath $src -PathType Leaf)) { throw "Missing runtime module: $src" }
    New-Item -ItemType Directory -Path (Split-Path -Parent $dst) -Force | Out-Null
    Copy-Item -LiteralPath $src -Destination $dst
}
Get-ChildItem -LiteralPath $compiledDir -Filter '*.dll' -File | Copy-Item -Destination $dist

$pkgRuntime = Join-Path $RepoRoot 'beygram\build\package-runtime-components.ps1'
if (Test-Path -LiteralPath $pkgRuntime) {
    & $pkgRuntime -TargetPortableDir $dist
}

$sourceSha = git -C $RepoRoot rev-parse HEAD
$buildMetaJson = [ordered]@{
    build      = 0
    channel    = 'local'
    version    = $version
    source_sha = $sourceSha
} | ConvertTo-Json -Compress
[System.IO.File]::WriteAllText((Join-Path $dist 'beygram-build.json'), $buildMetaJson, [System.Text.UTF8Encoding]::new($false))

$portableZip = Join-Path $artifactsDir "BeyGram-$version-win64-portable.zip"
Compress-Archive -Path (Join-Path $dist '*') -DestinationPath $portableZip -Force
Write-Host "Portable package created: $portableZip"
