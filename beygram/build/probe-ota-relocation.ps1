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

function Invoke-PinnedBuild([string[]]$Commands) {
    @('@echo off',
        ('call "{0}" -vcvars_ver=14.44 10.0.26100.0 || exit /b 1' -f $vcvars),
        'if not "%VCToolsVersion:~0,5%"=="14.44" exit /b 1',
        'if not "%WindowsSDKVersion:~0,12%"=="10.0.26100.0" exit /b 1') +
        $Commands + @('exit /b %errorlevel%') |
        Set-Content -LiteralPath $batch -Encoding ascii
    $result = Invoke-BeygramRestrictedCommand -BatchPath $batch -OtaTestLinkDetail
    if ($result.ExitCode -ne 0) { throw 'Pinned OTA relocation compile/link failed.' }
}

try {
    $configure = 'cd /d "{0}\Telegram" && call configure.bat x64 -D DESKTOP_APP_DISABLE_AUTOUPDATE=ON -D TDESKTOP_API_TEST=ON -D TDESKTOP_BUILD_UPDATE_TESTS=ON -D BEYGRAM_OTA_RELOCATION_PROBE=ON -DBEYGRAM_LIMIT_MSVC_PROCESSES=ON' -f $repo
    if ($Mode -eq 'Donor') {
        # The donor has no pin, no signing key and no package.
        $configure += ' -D BEYGRAM_OTA_BUILD=0 -D BEYGRAM_OTA_CHANNEL= -D BEYGRAM_OTA_VERSION= -D BEYGRAM_OTA_PUBLIC_KEY_FILE= -D BEYGRAM_OTA_RELOCATION_OBJECT= || exit /b 1'
        Invoke-PinnedBuild @($configure, ('"{0}" --build "{1}" --config Release --target beygram_ota_relocation_donor --parallel 1' -f $cmake, $out))
        $found = @(Get-ChildItem -LiteralPath $out -Filter beygram_ota_contract.obj -Recurse -File |
            Where-Object { $_.DirectoryName -cmatch '[\\/]beygram_ota_relocation_donor[.]dir[\\/]Release(?:[\\/]|$)' })
        if ($found.Count -ne 1 -or $found[0].Length -le 0 -or $found[0].Length -gt $objectLimit) {
            throw 'The exact key-free object was missing or exceeded the 8 MiB pilot cap.'
        }
        New-Item -ItemType Directory -Path $Bundle | Out-Null
        Copy-Item -LiteralPath $found[0].FullName -Destination $object
        $hash = (Get-FileHash -LiteralPath $object -Algorithm SHA256).Hash
        "object_sha256=$hash" >> $env:GITHUB_OUTPUT
        "object_size=$($found[0].Length)" >> $env:GITHUB_OUTPUT
        Write-Output "BEYGRAM_OTA_RELOCATION_DONOR bytes=$($found[0].Length) sha256=$hash source=$env:BEYGRAM_EXACT_SOURCE"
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
    $configure += (' -D BEYGRAM_OTA_BUILD=42 -D BEYGRAM_OTA_CHANNEL=dev -D BEYGRAM_OTA_VERSION=0.0.1.0 -D "BEYGRAM_OTA_PUBLIC_KEY_FILE={0}" -D "BEYGRAM_OTA_RELOCATION_OBJECT={1}" || exit /b 1' -f $public, $object)
    Invoke-PinnedBuild @($configure, ('"{0}" --build "{1}" --config Release --target beygram_ota_relocation_link --parallel 1' -f $cmake, $out))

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
