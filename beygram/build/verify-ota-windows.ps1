# Only used on disposable GitHub Windows runners. No real account, production
# API credential, release/deployment, signing pin, or component upload.
[CmdletBinding()]
param(
    [ValidateSet('Runner', 'IsolatedUser')]
    [string]$Mode = 'Runner',
    [string]$Fixture,
    [string]$ExpectedLocalAppData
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
$openssl = (Get-Command openssl.exe -ErrorAction Stop).Source
$nonce = [guid]::NewGuid().ToString('N').Substring(0, 10)
$accountName = "BgOta$nonce"
$fixtureRoot = Join-Path $env:ProgramData "BeyGram-OtaVerification-$nonce"
$keys = Join-Path $env:RUNNER_TEMP "beygram-ota-key-$nonce"
New-Item -ItemType Directory -Path $fixtureRoot, $keys | Out-Null
$ruleName = "BeyGram OTA acceptance $nonce"
$accountCreated = $false
$child = $null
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
    $build = Join-Path $repo 'beygram\build\build-windows.ps1'
    & $build -Configuration Release -SkipDependencies -PortableOnly -OtaVerification
    $archive = Join-Path $repo 'dist\BeyGram-win64-portable.zip'
    $old = Join-Path $fixtureRoot 'old'
    Expand-Archive -LiteralPath $archive -DestinationPath $old

    foreach ($target in 'test_beygram_ota_contract.exe', 'test_beygram_ota_archive.exe') {
        $test = Get-ChildItem -LiteralPath (Join-Path $repo 'out') -Recurse -Filter $target -File |
            Where-Object { $_.Directory.Name -in 'Release','out' } | Select-Object -First 1
        if (-not $test) { throw "Missing $target." }
        & $test.FullName
        if ($LASTEXITCODE -ne 0) { throw "$target failed." }
        Write-Output "PASS: $target"
    }

    $env:BEYGRAM_OTA_BUILD = '43'
    & $build -Configuration Release -SkipDependencies -PortableOnly -OtaVerification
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
} finally {
    if ($child -and -not $child.HasExited) { $child.Kill(); $child.WaitForExit() }
    Get-NetFirewallRule -DisplayName $ruleName -ErrorAction SilentlyContinue |
        Remove-NetFirewallRule -ErrorAction SilentlyContinue
    if ($accountCreated) { Remove-LocalUser -Name $accountName -ErrorAction SilentlyContinue }
    Remove-Item -LiteralPath $keys, $fixtureRoot -Recurse -Force -ErrorAction SilentlyContinue
}
