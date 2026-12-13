# Same-run, Windows PR-only proof using two disposable GitHub runners.
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][ValidateSet('Donor', 'Receiver')][string]$Mode,
    [Parameter(Mandatory = $true)][string]$Bundle
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
if ($env:GITHUB_ACTIONS -cne 'true' -or $env:GITHUB_EVENT_NAME -cne 'pull_request' -or
        $env:GITHUB_REPOSITORY -cne 'Beykus-Y/BeyGram-Windows' -or
        $env:GITHUB_JOB -cne "ota-relocation-$($Mode.ToLowerInvariant())" -or -not $IsWindows -or
        -not $env:RUNNER_TEMP -or $env:BEYGRAM_EXACT_SOURCE -cnotmatch '^[0-9a-f]{40}$' -or
        $env:BEYGRAM_API_ID -or $env:BEYGRAM_API_HASH) {
    throw 'The OTA relocation pilot requires the isolated Windows PR job without API credentials.'
}
$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
if ((& git -C $repo rev-parse HEAD) -cne $env:BEYGRAM_EXACT_SOURCE -or $LASTEXITCODE -ne 0) {
    throw 'The OTA relocation pilot checked out an unexpected source.'
}

. (Join-Path $PSScriptRoot 'telemetry.ps1')
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs = & $vswhere -latest -products '*' -version '[18.0,19.0)' -requires Microsoft.VisualStudio.Component.Windows11SDK.26100 -property installationPath
if ($LASTEXITCODE -ne 0 -or -not $vs) { throw 'No pinned VS installation for the OTA relocation pilot.' }
$vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
if (-not (Test-Path -LiteralPath $vcvars -PathType Leaf)) { throw 'No pinned VS environment for the OTA relocation pilot.' }
$cmake = (Get-Command cmake.exe -ErrorAction Stop).Source
$out = Join-Path $repo 'out'
$env:QT = '6.12.0'
$object = Join-Path $Bundle 'ota-contract.obj'
$tmp = Join-Path $env:RUNNER_TEMP ("ota-relocation-" + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $tmp | Out-Null
$batch = Join-Path $tmp 'pilot.cmd'
$shaPattern = '^[A-F0-9]{64}$'
$objectLimit = 8MB

function Invoke-PinnedBuild {
    param(
        [Parameter(Mandatory = $true)][ValidateSet('configure', 'generators', 'selected_app_object', 'receiver_link')][string]$Stage,
        [Parameter(Mandatory = $true)][string[]]$Commands
    )
    # Stage diagnostics must not become part of the selected object return value.
    Write-Host "BEYGRAM_OTA_APP_PILOT_STAGE $Stage"
    $env:VSLANG = '1033'
    @('@echo off',
        ('call "{0}" -vcvars_ver=14.44 10.0.26100.0 || exit /b 1' -f $vcvars),
        'if not "%VCToolsVersion:~0,5%"=="14.44" exit /b 1',
        'if not "%WindowsSDKVersion:~0,12%"=="10.0.26100.0" exit /b 1') +
        $Commands + @('exit /b %errorlevel%') |
        Set-Content -LiteralPath $batch -Encoding ascii
    $result = Invoke-BeygramRestrictedCommand -BatchPath $batch -OtaTestLinkDetail -OtaTestCompileDetail
    if ($result.ExitCode -ne 0) { throw "Pinned OTA relocation stage failed: $Stage." }
}

function Build-SelectedTelegramObject([string]$Configure) {
    # Install only the generated header prerequisites used by the real
    # Telegram forced include. Do not build the Telegram target or an exe.
    Invoke-PinnedBuild -Stage configure -Commands @($Configure)
    # The forced stdafx.h includes lib_ui/ui/emoji_config.h, which uses this
    # byproduct of lib_ui_emoji (the exact C1083 reported by the prior pilot).
    Invoke-PinnedBuild -Stage generators -Commands @(('"{0}" --build "{1}" --config Release --target td_scheme_scheme lib_ui_palette lib_ui_styles td_ui_styles td_lang_lang lib_ui_emoji --parallel 1' -f $cmake, $out))
    $emojiHeader = Join-Path $out 'Telegram\lib_ui\gen\emoji.h'
    if (-not (Test-Path -LiteralPath $emojiHeader -PathType Leaf) -or
            (Get-Item -LiteralPath $emojiHeader).Length -le 0) {
        throw 'The lib_ui_emoji target did not produce the expected nonempty emoji.h header.'
    }
    Write-Host 'BEYGRAM_OTA_APP_EMOJI_HEADER_GENERATED'
    $projectPath = Join-Path $out 'Telegram\Telegram.vcxproj'
    [xml]$project = Get-Content -LiteralPath $projectPath -Raw
    $sourceMatches = @($project.SelectNodes("//*[local-name()='ClCompile'][@Include]") | Where-Object {
        $_.GetAttribute('Include') -cmatch '[\\/]core[\\/]beygram_ota_contract[.]cpp$'
    })
    if ($sourceMatches.Count -ne 1) { throw 'No unique manifest-verifier compile item in Telegram.vcxproj.' }
    $sourceItem = $sourceMatches[0].GetAttribute('Include')
    $references = @($project.SelectNodes("//*[local-name()='ProjectReference'][@Include]")).Count
    $sourceFiles = @($project.SelectNodes("//*[local-name()='ClCompile'][@Include]")).Count
    $release = @($project.SelectNodes("//*[local-name()='ItemDefinitionGroup'][contains(@Condition, 'Release|x64')]/*[local-name()='ClCompile']"))
    if ($release.Count -ne 1) { throw 'No unique Telegram MSVC Release/x64 compile profile.' }
    $profile = $release[0].OuterXml
    if ($profile -cnotmatch '<ForcedIncludeFiles>[^<]*stdafx[.]h' -or
            $profile -cmatch '<PrecompiledHeader>(Use|Create)</PrecompiledHeader>' -or
            $profile -cnotmatch '<ProcessorNumber>1</ProcessorNumber>') {
        throw 'Selected source must use the actual hosted forced-include, no-PCH, /MP1 profile.'
    }

    $appIntermediate = Join-Path $out 'Telegram\Telegram.dir\Release'
    $before = if (Test-Path -LiteralPath $appIntermediate) {
        @(Get-ChildItem -LiteralPath $appIntermediate -Filter '*.obj' -Recurse -File).Count
    } else { 0 }
    if ($before -ne 0) { throw 'The Telegram selected-source pilot requires a clean app intermediate tree.' }
    # Microsoft's single-file VC target: exact project item identity and
    # BuildProjectReferences=false; prove only one app object appeared.
    Invoke-PinnedBuild -Stage selected_app_object -Commands @(('MSBuild.exe "{0}" /m:1 /nologo /t:ClCompile /p:Configuration=Release /p:Platform=x64 /p:BuildProjectReferences=false /p:SelectedFiles="{1}"' -f $projectPath, $sourceItem))
    $objects = @(Get-ChildItem -LiteralPath $appIntermediate -Filter '*.obj' -Recurse -File)
    if ($objects.Count -ne 1 -or $objects[0].Name -cne 'beygram_ota_contract.obj' -or
            $objects[0].Length -le 0 -or $objects[0].Length -gt $objectLimit) {
        throw 'The exact selected app object was missing, non-exclusive, or exceeded the 8 MiB pilot cap.'
    }
    $pdbs = @(Get-ChildItem -LiteralPath $appIntermediate -Filter '*.pdb' -Recurse -File)
    $pdbBytes = [long]0
    foreach ($pdb in $pdbs) { $pdbBytes += [long]$pdb.Length }
    $objectText = [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($objects[0].FullName))
    $absolutePdbString = $objectText -match '(?i)[a-z]:[\\/][^\x00-\x20]{1,250}[.]pdb(?:\x00|$)'
    $mode = $release[0].SelectSingleNode("*[local-name()='DebugInformationFormat']")
    $debugFormat = if ($mode -and $mode.InnerText -cin @('ProgramDatabase', 'EditAndContinue', 'OldStyle', 'None')) {
        $mode.InnerText
    } else { 'not_explicit' }
    $readLogs = @(Get-ChildItem -LiteralPath $appIntermediate -Recurse -Filter 'CL.read.*.tlog' -File)
    $readTrace = @($readLogs | ForEach-Object { Get-Content -LiteralPath $_.FullName })
    if ($readTrace -notcontains $emojiHeader) {
        throw 'The selected app compile did not prove a read of the generated lib_ui emoji header.'
    }
    if ($readTrace -match '(?i)[\\/]beygram_ota_config[.]h$') {
        throw 'The selected key-free app source unexpectedly consumed the trust-pin header.'
    }
    $meta = [ordered]@{
        schema = 1; target = 'Telegram'; configuration = 'Release_x64';
        source = 'beygram_ota_contract.cpp'; object_bytes = $objects[0].Length;
        project_compile_items = $sourceFiles; project_references = $references;
        generated_scheme_read = [bool]($readTrace -match '(?i)[\\/]scheme[.]h$');
        generated_palette_read = [bool]($readTrace -match '(?i)[\\/]palette[.]h$');
        generated_basic_style_read = [bool]($readTrace -match '(?i)[\\/]style_basic[.]h$');
        generated_emoji_read = $true;
        tracking_available = ($readLogs.Count -gt 0);
        compiler_debug_format = $debugFormat; compiler_pdb_count = $pdbs.Count;
        compiler_pdb_bytes = $pdbBytes; object_absolute_pdb_string_detected = $absolutePdbString
    }
    Write-Host ('BEYGRAM_OTA_APP_OBJECT_BOUNDARY ' + ($meta | ConvertTo-Json -Compress))
    return $objects[0]
}

function Get-RelinkProfile {
    [xml]$project = Get-Content -LiteralPath (Join-Path $out 'Telegram\Telegram.vcxproj') -Raw
    $release = @($project.SelectNodes("//*[local-name()='ItemDefinitionGroup'][contains(@Condition, 'Release|x64')]"))
    if ($release.Count -ne 1) { throw 'No unique generated Telegram Release/x64 profile.' }
    $compile = $release[0].SelectSingleNode("*[local-name()='ClCompile']")
    $link = $release[0].SelectSingleNode("*[local-name()='Link']")
    if (-not $compile -or -not $link) { throw 'The generated Telegram profile lacks compiler or linker metadata.' }
    $profile = [ordered]@{}
    foreach ($pair in @(@('compile_debug', $compile, 'DebugInformationFormat'),
            @('link_debug', $link, 'GenerateDebugInformation'),
            @('link_icf', $link, 'EnableCOMDATFolding'),
            @('link_ref', $link, 'OptimizeReferences'))) {
        $node = $pair[1].SelectSingleNode("*[local-name()='$($pair[2])']")
        $profile[$pair[0]] = if ($node) { $node.InnerText } else { '' }
        if ($node -and $pair[0] -cne 'link_ref') { [void]$node.ParentNode.RemoveChild($node) }
    }
    # CMake may omit the PDB output field when the linker no longer writes it.
    $pdb = $link.SelectSingleNode("*[local-name()='ProgramDatabaseFile']")
    if ($pdb) { [void]$pdb.ParentNode.RemoveChild($pdb) }
    $profile.project_without_debug_fields = $project.OuterXml
    $profile.header = Get-Content -LiteralPath (Join-Path $out 'Telegram\beygram_ota_config.h') -Raw
    return $profile
}

function Confirm-RelinkProfiles([string]$Configure) {
    $configureA = $Configure + ' -D BEYGRAM_OTA_RELINK_PROFILE_PROBE=OFF || exit /b 1'
    $configureB = $Configure.Replace('BEYGRAM_OTA_BUILD=42', 'BEYGRAM_OTA_BUILD=43') +
        ' -D BEYGRAM_OTA_RELINK_PROFILE_PROBE=ON || exit /b 1'
    if ($configureB -cnotmatch 'BEYGRAM_OTA_BUILD=43\b') { throw 'Missing expected candidate build constant.' }
    $timer = [Diagnostics.Stopwatch]::StartNew()
    Invoke-PinnedBuild -Stage configure -Commands @($configureA)
    $a = Get-RelinkProfile
    $aMs = $timer.ElapsedMilliseconds
    $timer.Restart()
    $configureAWithoutPdb = $Configure + ' -D BEYGRAM_OTA_RELINK_PROFILE_PROBE=ON || exit /b 1'
    Invoke-PinnedBuild -Stage configure -Commands @($configureAWithoutPdb)
    $aWithoutPdb = Get-RelinkProfile
    $aWithoutPdbMs = $timer.ElapsedMilliseconds
    $timer.Restart()
    Invoke-PinnedBuild -Stage configure -Commands @($configureB)
    $b = Get-RelinkProfile
    $bMs = $timer.ElapsedMilliseconds
    if ($aWithoutPdb.compile_debug -cne $b.compile_debug -or $aWithoutPdb.link_debug -cne $b.link_debug -or
            $aWithoutPdb.link_ref -cne $b.link_ref -or $aWithoutPdb.link_icf -cne $b.link_icf -or
            $aWithoutPdb.project_without_debug_fields -cne $b.project_without_debug_fields -or
            $aWithoutPdb.header -cne $a.header) {
        throw 'Test builds A and B do not share the identical no-PDB Release project and baseline trust pin.'
    }
    if ($a.compile_debug -cne 'OldStyle' -or $b.compile_debug -cnotin @('', 'None') -or
            $a.link_debug -cnotin @('true','DebugFull') -or $b.link_debug -cne 'false' -or
            $a.link_icf -cnotin @('', 'false') -or $b.link_icf -cne 'false' -or
            $a.link_ref -cne 'true' -or $b.link_ref -cne 'true' -or
            $a.project_without_debug_fields -cne $b.project_without_debug_fields) {
        # Only pass/fail fields: never show the generated project, command,
        # trust header, or any XML path/value from either build.
        $evidence = [ordered]@{
            compile_a_expected = ($a.compile_debug -ceq 'OldStyle');
            compile_b_expected = ($b.compile_debug -cin @('', 'None'));
            link_a_expected = ($a.link_debug -cin @('true','DebugFull'));
            link_b_expected = ($b.link_debug -ceq 'false');
            icf_a_expected = ($a.link_icf -cin @('', 'false'));
            icf_b_expected = ($b.link_icf -ceq 'false');
            ref_a_expected = ($a.link_ref -ceq 'true');
            ref_b_expected = ($b.link_ref -ceq 'true');
            same_normalized_project = ($a.project_without_debug_fields -ceq $b.project_without_debug_fields)
        }
        Write-Host ('BEYGRAM_OTA_RELINK_PROFILE_REJECTED ' + ($evidence | ConvertTo-Json -Compress))
        throw 'The generated profile did not preserve the full Telegram project outside the allowlisted debug fields and the previous NOICF default.'
    }
    if ($a.header -cnotmatch 'auto kBuild = 42LL;' -or
            $a.header.Replace('auto kBuild = 42LL;', 'auto kBuild = 43LL;') -cne $b.header) {
        throw 'The two generated trust headers must differ only in the build constant.'
    }
    Write-Host "BEYGRAM_OTA_RELINK_PROFILE_PASSED configure_baseline_ms=$aMs configure_a_ms=$aWithoutPdbMs configure_b_ms=$bMs app_compile=not_run app_link=not_run"
}

try {
    $configure = 'cd /d "{0}\Telegram" && call configure.bat x64 -D DESKTOP_APP_DISABLE_AUTOUPDATE=ON -D TDESKTOP_API_TEST=ON -D TDESKTOP_BUILD_UPDATE_TESTS=ON -D BEYGRAM_OTA_RELOCATION_PROBE=ON -DBEYGRAM_LIMIT_MSVC_PROCESSES=ON' -f $repo
    if ($Mode -eq 'Donor') {
        # The donor has no pin, no signing key and no package.
        $configure += ' -D BEYGRAM_OTA_BUILD=0 -D BEYGRAM_OTA_CHANNEL= -D BEYGRAM_OTA_VERSION= -D BEYGRAM_OTA_PUBLIC_KEY_FILE= -D BEYGRAM_OTA_RELOCATION_OBJECT= || exit /b 1'
        $found = Build-SelectedTelegramObject -Configure $configure
        New-Item -ItemType Directory -Path $Bundle | Out-Null
        Copy-Item -LiteralPath $found.FullName -Destination $object
        $hash = (Get-FileHash -LiteralPath $object -Algorithm SHA256).Hash
        "object_sha256=$hash" >> $env:GITHUB_OUTPUT
        "object_size=$($found.Length)" >> $env:GITHUB_OUTPUT
        Write-Output "BEYGRAM_OTA_RELOCATION_DONOR bytes=$($found.Length) sha256=$hash source=$env:BEYGRAM_EXACT_SOURCE"
        return
    }

    $files = @(Get-ChildItem -LiteralPath $Bundle -Force)
    if ($files.Count -ne 1 -or $files[0].PSIsContainer -or $files[0].Name -cne 'ota-contract.obj' -or
            ($files[0].Attributes -band [IO.FileAttributes]::ReparsePoint) -or
            $env:BEYGRAM_OTA_OBJECT_EXPECTED_SHA -cnotmatch $shaPattern -or
            $env:BEYGRAM_OTA_OBJECT_EXPECTED_SIZE -cnotmatch '^[1-9][0-9]{0,7}$' -or
            $files[0].Length -gt $objectLimit -or $files[0].Length -ne [long]$env:BEYGRAM_OTA_OBJECT_EXPECTED_SIZE -or
            (Get-FileHash -LiteralPath $object -Algorithm SHA256).Hash -cne $env:BEYGRAM_OTA_OBJECT_EXPECTED_SHA) {
        throw 'The same-run key-free object failed its naming, size or content digest check.'
    }
    $openssl = (Get-Command openssl.exe -ErrorAction Stop).Source
    $secret = Join-Path $tmp 'secret.pem'
    $public = Join-Path $tmp 'pin.pem'
    & $openssl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:3072 -out $secret
    if ($LASTEXITCODE -ne 0) { throw 'Ephemeral receiver key generation failed.' }
    & $openssl pkey -in $secret -pubout -out $public
    if ($LASTEXITCODE -ne 0) { throw 'Ephemeral receiver pin generation failed.' }
    $configure += (' -D BEYGRAM_OTA_BUILD=42 -D BEYGRAM_OTA_CHANNEL=dev -D BEYGRAM_OTA_VERSION=0.0.1.0 -D "BEYGRAM_OTA_PUBLIC_KEY_FILE={0}" -D "BEYGRAM_OTA_RELOCATION_OBJECT={1}"' -f $public, $object)
    Confirm-RelinkProfiles -Configure $configure
    # Return to the unmodified normal profile before the existing signature fixture.
    Invoke-PinnedBuild -Stage configure -Commands @($configure + ' -D BEYGRAM_OTA_RELINK_PROFILE_PROBE=OFF || exit /b 1')
    $clock = Join-Path $tmp 'fixture-link'
    $clockTargets = Join-Path $PSScriptRoot 'ota-link-clock.targets'
    Invoke-PinnedBuild -Stage receiver_link -Commands @(('"{0}" --build "{1}" --config Release --target beygram_ota_relocation_link --parallel 1 -- /p:ForceImportAfterCppTargets="{2}" /p:BeyGramOtaClockPrefix="{3}" /p:BeyGramOtaClockTarget=beygram_ota_relocation_link' -f $cmake, $out, $clockTargets, $clock))
    $linkStart = [long](Get-Content -LiteralPath "$clock.start" -Raw).Trim([char]0xfeff).Trim()
    $linkEnd = [long](Get-Content -LiteralPath "$clock.end" -Raw).Trim([char]0xfeff).Trim()
    if ($linkStart -le 0 -or $linkEnd -le $linkStart -or
            ($linkEnd - $linkStart) -gt [TimeSpan]::FromMinutes(3).Ticks) {
        throw 'The real fixture link did not produce bounded link start and end evidence.'
    }
    Write-Host "BEYGRAM_OTA_LINK_CLOCK_FIXTURE_PASSED link_ms=$([long](($linkEnd - $linkStart) / 10000))"

    $payload = Join-Path $tmp 'payload'
    $manifest = Join-Path $tmp 'manifest.json'
    $signature = Join-Path $tmp 'manifest.sig'
    [IO.File]::WriteAllText($payload, 'synthetic OTA payload', [Text.UTF8Encoding]::new($false))
    $record = [ordered]@{
        schema = 1; app = 'beygram-desktop'; channel = 'dev'; platform = 'win64'; build = 43;
        version = '0.0.2.0'; tag = 'desktop-dev-43'; asset = 'BeyGram-win64-portable.zip';
        size = (Get-Item -LiteralPath $payload).Length;
        sha256 = (Get-FileHash -LiteralPath $payload -Algorithm SHA256).Hash.ToLowerInvariant()
    }
    [IO.File]::WriteAllText($manifest, ($record | ConvertTo-Json -Compress), [Text.UTF8Encoding]::new($false))
    & $openssl dgst -sha256 -sign $secret -out $signature $manifest
    if ($LASTEXITCODE -ne 0) { throw 'Synthetic package signing failed.' }
    Remove-Item -LiteralPath $secret -Force
    $exe = Join-Path $out 'Release\beygram_ota_relocation_link.exe'
    & $exe $manifest $signature $payload
    if ($LASTEXITCODE -ne 0) { throw "Relocated link/signature assertion failed (exit $LASTEXITCODE)." }
    Write-Output "BEYGRAM_OTA_RELOCATION_PASSED object_sha256=$env:BEYGRAM_OTA_OBJECT_EXPECTED_SHA source=$env:BEYGRAM_EXACT_SOURCE"
} finally {
    Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
}
