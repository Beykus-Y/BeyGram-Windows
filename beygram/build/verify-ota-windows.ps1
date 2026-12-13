# Only used on disposable GitHub Windows runners. No real account, production
# API credential, release/deployment, signing pin, or component upload.
[CmdletBinding()]
param(
    [ValidateSet('Runner', 'BuildBootstrap', 'BuildCandidate', 'AcceptFixtures', 'CleanupFixtures', 'IsolatedUser')]
    [string]$Mode = 'Runner',
    [string]$Fixture,
    [string]$ExpectedLocalAppData,
    [switch]$ComponentOnly,
    [switch]$DnsLinkProbe
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

function Wait-Window([string]$Exe) {
    $timer = [Diagnostics.Stopwatch]::StartNew()
    do {
        $p = Get-Process -Name BeyGram -ErrorAction SilentlyContinue |
            Where-Object { $_.Path -ieq $Exe -and $_.MainWindowHandle -ne [IntPtr]::Zero -and $_.Responding } |
            Select-Object -First 1
        if ($p) { return $p }
        Start-Sleep -Milliseconds 500
    } while ($timer.Elapsed.TotalSeconds -lt 100)
    throw 'The expected BeyGram binary did not present a responsive window.'
}

function Stop-FixtureApp([Diagnostics.Process]$Process) {
    if (-not $Process -or $Process.HasExited) { return }
    $signal = Start-Process -FilePath $Process.Path -ArgumentList '-quit' -PassThru
    if (-not $Process.WaitForExit(15000)) { $Process.Kill(); $Process.WaitForExit() }
    if (-not $signal.WaitForExit(3000)) { $signal.Kill(); $signal.WaitForExit() }
}

function Test-QtDnsLink([string]$Repo) {
    $telemetry = Join-Path $Repo 'beygram\build\telemetry.ps1'
    . $telemetry
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $vs = & $vswhere -latest -products '*' -version '[18.0,19.0)' -requires Microsoft.VisualStudio.Component.Windows11SDK.26100 -property installationPath
    if ($LASTEXITCODE -ne 0 -or -not $vs) { throw 'No pinned VS installation for the Qt DNS link probe.' }
    $vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
    if (-not (Test-Path -LiteralPath $vcvars -PathType Leaf)) { throw 'No pinned VS environment for the Qt DNS link probe.' }
    $cmake = (Get-Command cmake.exe -ErrorAction Stop).Source
    $out = Join-Path $Repo 'out'
    $batch = Join-Path $env:RUNNER_TEMP ('beygram-ota-dns-' + [guid]::NewGuid().ToString('N') + '.cmd')
    try {
        foreach ($target in 'beygram_ota_dns_link_baseline', 'beygram_ota_dns_link_fixed') {
            # Same compiler, configuration, sources and dependencies on both
            # routes. Only dnsapi.lib differs; never print native text.
            @('@echo off',
                ('call "{0}" -vcvars_ver=14.44 10.0.26100.0 || exit /b 1' -f $vcvars),
                'if not "%VCToolsVersion:~0,5%"=="14.44" exit /b 1',
                'if not "%WindowsSDKVersion:~0,12%"=="10.0.26100.0" exit /b 1',
                ('"{0}" --build "{1}" --config Release --target {2} --parallel 1' -f $cmake, $out, $target),
                'exit /b %errorlevel%') | Set-Content -LiteralPath $batch -Encoding ascii
            $records = @(Invoke-BeygramRestrictedCommand -BatchPath $batch -OtaTestLinkDetail 6>&1)
            $native = $records[-1]
            $messages = @($records | Where-Object { $_ -is [Management.Automation.InformationRecord] } |
                ForEach-Object { [string]$_ })
            if ($target -ceq 'beygram_ota_dns_link_baseline') {
                $knownImports = @($messages | Where-Object {
                    $_ -cmatch '^BEYGRAM_OTA_TEST_LINK_SYMBOL LNK(?:2001|2019) (?:__imp_)?(?:DnsQuery_W|DnsRecordListFree|DnsFree|DnsWriteQuestionToBuffer_W|DnsExtractRecordsFromMessage_W)$'
                })
                if ($native.ExitCode -eq 0 -or -not $knownImports.Count) {
                    $messages | Write-Output
                    throw 'The unchanged Qt link did not reproduce a missing DNSAPI import.'
                }
                $knownImports | Write-Output
                Write-Output 'BEYGRAM_OTA_DNS_BASELINE_REPRODUCED'
            } elseif ($native.ExitCode -ne 0) {
                $messages | Write-Output
                throw 'Adding dnsapi.lib did not produce the real Qt DNS executable.'
            }
        }
        $fixed = Join-Path $out 'Release\beygram_ota_dns_link_fixed.exe'
        if (-not (Test-Path -LiteralPath $fixed -PathType Leaf)) { throw 'No linked Qt DNS probe executable.' }
        & $fixed
        if ($LASTEXITCODE -ne 0) { throw 'The linked Qt DNS client did not start correctly.' }
        Write-Output 'BEYGRAM_OTA_DNS_LINK_FIX_PASSED'
    } finally {
        Remove-Item -LiteralPath $batch -Force -ErrorAction SilentlyContinue
    }
}

if ($Mode -eq 'IsolatedUser') {
    # The driver selects a dedicated non-admin account, profile and app paths.
    $winIdentity = [Security.Principal.WindowsIdentity]::GetCurrent()
    $winPrincipal = [Security.Principal.WindowsPrincipal]::new($winIdentity)
    if ($winIdentity.Name.Split('\')[-1] -cnotmatch '^BgOta[0-9a-f]{10}$' -or
        (Split-Path -Leaf $Fixture) -cnotmatch '^BeyGram-OtaVerification-[0-9a-f]{10}$' -or
        $winPrincipal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
        throw 'The updater smoke process must be unprivileged.'
    }
    $local = [Environment]::GetFolderPath([Environment+SpecialFolder]::LocalApplicationData)
    $roaming = [Environment]::GetFolderPath([Environment+SpecialFolder]::ApplicationData)
    if ($local -ine $ExpectedLocalAppData -or -not $roaming) {
        throw 'The standard user did not load the expected isolated profile.'
    }
    $env:APPDATA = $roaming
    $env:LOCALAPPDATA = $local
    $profileDir = Join-Path $roaming 'BeyGram Desktop'
    $cache = Join-Path $local 'BeyGram Desktop\OTA-v1\dev'
    if ((Test-Path -LiteralPath $profileDir) -or (Test-Path -LiteralPath $cache)) {
        throw 'Verification requires a clean dedicated profile.'
    }
    New-Item -ItemType Directory -Path $profileDir, $cache -Force | Out-Null
    $marker = Join-Path $profileDir 'ota-test-sentinel.txt'
    Set-Content -LiteralPath $marker -Value 'preserve this profile' -Encoding ascii
    $old = Join-Path $Fixture 'old\BeyGram.exe'
    $new = Join-Path $cache 'run-43\BeyGram.exe'
    $staged = Join-Path $cache 'candidate-43.bgo'
    $floor = Join-Path $cache 'last-started-build'
    $stamp = Get-Content -LiteralPath (Join-Path $Fixture 'old\beygram-build.json') -Raw | ConvertFrom-Json
    $fixtureHash = (Get-FileHash -LiteralPath $old -Algorithm SHA256).Hash
    try {
        # Genuine package and signed metadata, then one changed signature byte.
        Copy-Item -LiteralPath (Join-Path $Fixture 'tampered.bgo') -Destination $staged
        $start = Start-Process -FilePath $old -WorkingDirectory (Split-Path -Parent $old) -PassThru
        $window = Wait-Window $old
        if ((Get-Content -LiteralPath $floor -Raw) -cne ('42|' + $stamp.version) -or
                (Test-Path -LiteralPath $new)) {
            throw 'The damaged signature did not fail closed.'
        }
        Write-Output 'PASS: rejected a bad signature without replacing or redirecting the first version.'
        Stop-FixtureApp $window
        if (-not $start.WaitForExit(4000)) { throw 'Bootstrap did not release its instance.' }

        Copy-Item -LiteralPath (Join-Path $Fixture 'signed.bgo') -Destination $staged -Force
        $start = Start-Process -FilePath $old -WorkingDirectory (Split-Path -Parent $old) -PassThru
        $window = Wait-Window $new
        if (-not $start.WaitForExit(4000) -or (Get-Content -LiteralPath $floor -Raw) -cne ('43|' + $stamp.version) -or
                (Get-Content -LiteralPath $marker).Trim() -cne 'preserve this profile' -or
                (Get-FileHash -LiteralPath $old -Algorithm SHA256).Hash -cne $fixtureHash) {
            throw 'The staged client did not hand off safely while preserving the original profile and executable.'
        }
        if (@(Get-Process -Name BeyGram -ErrorAction SilentlyContinue |
                Where-Object { $_.Path -ieq $old -or $_.Path -ieq $new }).Count -ne 1) {
            throw 'The launch left duplicate BeyGram processes.'
        }
        Write-Output 'PASS: authenticated build 43 opened, build 42 exited, profile and original executable are intact.'
        Stop-FixtureApp $window
        exit 0
    } finally {
        Get-Process -Name BeyGram -ErrorAction SilentlyContinue |
            Where-Object { $_.Path -ieq $old -or $_.Path -ieq $new } |
            Stop-Process -Force -ErrorAction SilentlyContinue
    }
}

if ($env:GITHUB_ACTIONS -cne 'true' -or $env:GITHUB_EVENT_NAME -cne 'pull_request' -or
        $env:GITHUB_REPOSITORY -cne 'Beykus-Y/BeyGram-Windows' -or
        -not $env:RUNNER_TEMP -or -not [OperatingSystem]::IsWindows()) {
    throw 'Refusing to set up a smoke-test user outside the disposable Windows PR job.'
}
$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$build = Join-Path $repo 'beygram\build\build-windows.ps1'
$archive = Join-Path $repo 'dist\BeyGram-win64-portable.zip'
if ($Mode -eq 'Runner') {
    if (-not ($ComponentOnly -or $DnsLinkProbe)) { throw 'Use the staged OTA acceptance steps for a full build.' }
    $openssl = (Get-Command openssl.exe -ErrorAction Stop).Source
    $keys = Join-Path $env:RUNNER_TEMP ('beygram-ota-probe-' + [guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $keys | Out-Null
    try {
        $secret = Join-Path $keys 'ephemeral-private.pem'
        $public = Join-Path $keys 'ephemeral-public.pem'
        & $openssl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:3072 -out $secret
        if ($LASTEXITCODE -ne 0) { throw 'Generating the ephemeral CI key failed.' }
        & $openssl pkey -in $secret -pubout -out $public
        if ($LASTEXITCODE -ne 0) { throw 'Exporting the ephemeral CI pin failed.' }
        $env:BEYGRAM_OTA_PUBLIC_KEY_FILE = $public
        $env:BEYGRAM_OTA_CHANNEL = 'dev'
        $env:BEYGRAM_OTA_BUILD = '42'
        & $build -Configuration Release -SkipDependencies -PortableOnly -OtaVerification -OtaTestsOnly
        if ($DnsLinkProbe) { Test-QtDnsLink -Repo $repo }
        Write-Output 'PASS: Windows OTA contract, archive, and widget helper; the Telegram client was not built.'
    } finally {
        Remove-Item -LiteralPath $keys -Recurse -Force -ErrorAction SilentlyContinue
    }
    return
}

# These stages share one disposable runner, not an uploaded key, app, or
# cache. Only fixed SHA/size receipts are exposed through Actions.
if ($ComponentOnly -or $DnsLinkProbe -or $env:GITHUB_JOB -cne 'ota-acceptance' -or
        $env:GITHUB_RUN_ID -cnotmatch '^[1-9][0-9]{0,20}$' -or
        $env:GITHUB_RUN_ATTEMPT -cnotmatch '^[1-9][0-9]{0,5}$' -or
        $env:BEYGRAM_EXACT_SOURCE -cnotmatch '^[0-9a-f]{40}$') {
    throw 'This phase is restricted to the exact disposable OTA acceptance job.'
}
$source = $env:BEYGRAM_EXACT_SOURCE
if ($Mode -ne 'CleanupFixtures' -and ((& git -C $repo rev-parse HEAD) -cne $source -or $LASTEXITCODE -ne 0)) {
    throw 'The OTA workspace does not match the recorded source.'
}
$attempt = "$env:GITHUB_RUN_ID/$env:GITHUB_RUN_ATTEMPT/$source"
$nonce = [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData([Text.Encoding]::UTF8.GetBytes($attempt))).Substring(0, 10).ToLowerInvariant()
$accountName = "BgOta$nonce"
$fixtureRoot = Join-Path $env:ProgramData "BeyGram-OtaVerification-$nonce"
$keys = Join-Path $env:RUNNER_TEMP "beygram-ota-key-$nonce"
$public = Join-Path $keys 'ephemeral-public.pem'
$secret = Join-Path $keys 'ephemeral-private.pem'
$ruleName = "BeyGram OTA acceptance $nonce"
$old = Join-Path $fixtureRoot 'old'
$oldExe = Join-Path $old 'BeyGram.exe'
$bootstrapHash = Join-Path $fixtureRoot 'bootstrap.sha256'
$bootstrapProfile = Join-Path $fixtureRoot 'bootstrap-profile.json'
$out = Join-Path $repo 'out'
$receipts = Join-Path $env:RUNNER_TEMP "beygram-ota-receipts-$nonce"
if ($Mode -eq 'CleanupFixtures') {
    Get-NetFirewallRule -DisplayName $ruleName -ErrorAction SilentlyContinue |
        Remove-NetFirewallRule -ErrorAction SilentlyContinue
    if (Get-LocalUser -Name $accountName -ErrorAction SilentlyContinue) {
        Remove-LocalUser -Name $accountName -ErrorAction SilentlyContinue
    }
    foreach ($path in @($keys, $fixtureRoot, $receipts)) {
        if (Test-Path -LiteralPath $path) { Remove-Item -LiteralPath $path -Recurse -Force }
    }
    return
}

function Save-BeyGramOtaReceipt([int]$Number, [string]$Hash) {
    $proof = [ordered]@{
        schema = 1; build = $Number; source_sha = $source; archive_sha256 = $Hash;
        archive_size = (Get-Item -LiteralPath $archive).Length
    }
    $json = $proof | ConvertTo-Json -Compress
    Set-Content -LiteralPath (Join-Path $receipts "build-$Number.json") -Value $json -Encoding ascii
    Write-Output "BEYGRAM_OTA_VERIFY_BUILD $json"
    "receipts=$receipts" >> $env:GITHUB_OUTPUT
}
function Assert-BeyGramOtaBudget([int]$MinimumMinutes) {
    if ($env:BEYGRAM_OTA_JOB_DEADLINE_EPOCH -cnotmatch '^[1-9][0-9]{9}$') {
        throw 'Missing the disposable runner time budget.'
    }
    $now = [DateTimeOffset]::UtcNow.ToUnixTimeSeconds()
    $remaining = [long]$env:BEYGRAM_OTA_JOB_DEADLINE_EPOCH - $now
    if ($remaining -lt ($MinimumMinutes * 60) -or $remaining -gt (355 * 60)) {
        throw 'The disposable Windows runner has insufficient time for this OTA validation phase.'
    }
    Write-Host "BEYGRAM_OTA_JOB_BUDGET remaining_s=$remaining minimum_s=$($MinimumMinutes * 60)"
}

function Get-BeyGramOtaBuildProfile([int]$BuildNumber) {
    $project = Join-Path $out 'Telegram\Telegram.vcxproj'
    $header = Get-Content -Raw -LiteralPath (Join-Path $out 'Telegram\beygram_ota_config.h')
    $numberLine = "auto kBuild = ${BuildNumber}LL;"
    if ($header.Split($numberLine, [StringSplitOptions]::None).Count -ne 2) {
        throw 'The generated trust header does not have the selected fixture build identity.'
    }
    $normalizedHeader = $header.Replace($numberLine,'auto kBuild = <fixture-build>;')
    return [ordered]@{
        project_sha256 = (Get-FileHash -LiteralPath $project -Algorithm SHA256).Hash;
        header_sha256 = [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData([Text.Encoding]::UTF8.GetBytes($normalizedHeader)))
    }
}

function Confirm-BeyGramOtaBootstrap {
    $expected = (Get-Content -LiteralPath $bootstrapHash -Raw).Trim()
    if ($expected -cnotmatch '^[A-F0-9]{64}$' -or (Get-FileHash -LiteralPath $oldExe -Algorithm SHA256).Hash -cne $expected) {
        throw 'Bootstrap executable does not match the exact build-42 checkpoint.'
    }
}

if ($Mode -in 'BuildBootstrap','BuildCandidate') {
    $openssl = (Get-Command openssl.exe -ErrorAction Stop).Source
    $env:BEYGRAM_OTA_PUBLIC_KEY_FILE = $public
    $env:BEYGRAM_OTA_CHANNEL = 'dev'
}
if ($Mode -eq 'BuildBootstrap') {
    # Never bootstrap from a previous attempt or race with unrelated work.
    New-Item -ItemType Directory -Path $fixtureRoot, $keys, $receipts | Out-Null
    & $openssl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:3072 -out $secret
    if ($LASTEXITCODE -ne 0) { throw 'Generating the ephemeral CI key failed.' }
    & $openssl pkey -in $secret -pubout -out $public
    if ($LASTEXITCODE -ne 0) { throw 'Exporting the ephemeral CI pin failed.' }
    Assert-BeyGramOtaBudget -MinimumMinutes 325
    $env:BEYGRAM_OTA_BUILD = '42'
    & $build -Configuration Release -SkipDependencies -PortableOnly -OtaVerification -OtaAcceptanceRelink
    Get-BeyGramOtaBuildProfile 42 | ConvertTo-Json -Compress | Set-Content -LiteralPath $bootstrapProfile -Encoding ascii
    & python (Join-Path $repo 'beygram\build\desktop-release.py') $archive $source 42
    if ($LASTEXITCODE -ne 0) { throw 'Build-42 package failed independent validation.' }
    $packageHash = (Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash
    Expand-Archive -LiteralPath $archive -DestinationPath $old
    Set-Content -LiteralPath $bootstrapHash -Value (Get-FileHash -LiteralPath $oldExe -Algorithm SHA256).Hash -Encoding ascii
    Save-BeyGramOtaReceipt -Number 42 -Hash $packageHash
    return
}
Confirm-BeyGramOtaBootstrap
if ($Mode -eq 'BuildCandidate') {
    if (-not (Test-Path -LiteralPath $secret -PathType Leaf) -or -not (Test-Path -LiteralPath $public -PathType Leaf)) {
        throw 'The original runner-only ephemeral signing key is not available.'
    }
    Assert-BeyGramOtaBudget -MinimumMinutes 20
    $env:BEYGRAM_OTA_BUILD = '43'
    & $build -Configuration Release -SkipDependencies -PortableOnly -OtaVerification -OtaAcceptanceRelink
    $aProfile = Get-Content -Raw -LiteralPath $bootstrapProfile | ConvertFrom-Json
    $bProfile = Get-BeyGramOtaBuildProfile 43
    if ($aProfile.project_sha256 -cne $bProfile.project_sha256 -or $aProfile.header_sha256 -cne $bProfile.header_sha256) {
        throw 'The actual A and B builds differed outside the single generated build-number constant.'
    }
    Write-Host 'BEYGRAM_OTA_IDENTICAL_A_B_PROJECT_PASSED'
    Assert-BeyGramOtaBudget -MinimumMinutes 11
    $manifest = Join-Path $fixtureRoot 'manifest.json'
    $signature = Join-Path $fixtureRoot 'manifest.sig'
    & python (Join-Path $repo 'beygram\build\desktop-release.py') $archive $env:BEYGRAM_EXACT_SOURCE 43 --manifest $manifest
    if ($LASTEXITCODE -ne 0) { throw 'The update candidate failed package validation.' }
    & $openssl dgst -sha256 -sign $secret -out $signature $manifest
    if ($LASTEXITCODE -ne 0) { throw 'Signing the CI fixture failed.' }
    & $openssl dgst -sha256 -verify $public -signature $signature $manifest
    if ($LASTEXITCODE -ne 0) { throw 'The CI fixture failed independent signature verification.' }

    @'
from pathlib import Path
import struct
import sys
a, m, s, d = (Path(arg) for arg in sys.argv[1:])
manifest, sig, archive = m.read_bytes(), s.read_bytes(), a.read_bytes()
header = struct.pack("<4sII", b"BGO1", len(manifest), len(sig))
(d / "signed.bgo").write_bytes(header + manifest + sig + archive)
tampered = bytes([sig[0] ^ 1]) + sig[1:]
(d / "tampered.bgo").write_bytes(header + manifest + tampered + archive)
'@ | python - $archive $manifest $signature $fixtureRoot
    if ($LASTEXITCODE -ne 0) { throw 'Preparing the offline OTA fixtures failed.' }
    Save-BeyGramOtaReceipt -Number 43 -Hash (Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash
    Remove-Item -LiteralPath $secret -Force
    return
}
Assert-BeyGramOtaBudget -MinimumMinutes 10
$accountCreated = $false
$child = $null
try {
    $password = ConvertTo-SecureString (([guid]::NewGuid().ToString('N')) + '@Bg7') -AsPlainText -Force
    New-LocalUser -Name $accountName -Password $password -Description 'Disposable BeyGram OTA CI' | Out-Null
    $accountCreated = $true
    $identity = "$env:COMPUTERNAME\$accountName"
    & icacls.exe $fixtureRoot /grant:r ("${identity}:(OI)(CI)M") /q
    if ($LASTEXITCODE -ne 0) { throw 'Granting access to the disposable test fixture failed.' }
    $expectedLocal = Join-Path "$env:SystemDrive\Users\$accountName" 'AppData\Local'
    $run = Join-Path $expectedLocal 'BeyGram Desktop\OTA-v1\dev\run-43'
    foreach ($path in @(
        (Join-Path $old 'BeyGram.exe'),
        (Join-Path $old 'modules\x64\TelegramWidgetHelper.exe'),
        (Join-Path $run 'BeyGram.exe'),
        (Join-Path $run 'modules\x64\TelegramWidgetHelper.exe')
    )) {
        New-NetFirewallRule -DisplayName $ruleName -Program $path -Direction Outbound -Action Block |
            Out-Null
    }
    $childScript = Join-Path $fixtureRoot 'isolated.ps1'
    Copy-Item -LiteralPath $PSCommandPath -Destination $childScript
    $pwsh = Join-Path $PSHOME 'pwsh.exe'
    $credential = [pscredential]::new($identity, $password)
    $stdout = Join-Path $fixtureRoot 'test-report.txt'
    $stderr = Join-Path $fixtureRoot 'test-errors.txt'
    $child = Start-Process -FilePath $pwsh -PassThru -LoadUserProfile -Credential $credential -WorkingDirectory $fixtureRoot `
        -ArgumentList @('-NoLogo', '-NoProfile', '-NonInteractive', '-File', ('"' + $childScript + '"'), '-Mode', 'IsolatedUser',
            '-Fixture', ('"' + $fixtureRoot + '"'), '-ExpectedLocalAppData', ('"' + $expectedLocal + '"')) `
        -RedirectStandardOutput $stdout -RedirectStandardError $stderr
    if (-not $child.WaitForExit(360000)) { throw 'The isolated Windows smoke test timed out.' }
    Get-Content -LiteralPath $stdout
    if ($child.ExitCode -ne 0) {
        Get-Content -LiteralPath $stderr | Write-Output
        throw "The isolated Windows smoke test failed (exit $($child.ExitCode))."
    }
    Write-Output 'BEYGRAM_OTA_OFFLINE_A_TO_B_PASSED'
} finally {
    if ($child -and -not $child.HasExited) { $child.Kill(); $child.WaitForExit() }
    Get-NetFirewallRule -DisplayName $ruleName -ErrorAction SilentlyContinue |
        Remove-NetFirewallRule -ErrorAction SilentlyContinue
    if ($accountCreated) { Remove-LocalUser -Name $accountName -ErrorAction SilentlyContinue }
}
