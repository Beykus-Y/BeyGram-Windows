# Reproduce the actual shallow PR no-cache case, with no external Git remote.
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$helper = (Resolve-Path (Join-Path $PSScriptRoot '../reuse-first-dev-handoff.ps1')).Path
$pwsh = (Get-Process -Id $PID).Path
$scratch = Join-Path ([IO.Path]::GetTempPath()) "beygram-handoff-$([Guid]::NewGuid().ToString('N'))"
$source = Join-Path $scratch 'source'
$shallow = Join-Path $scratch 'shallow'
$unborn = Join-Path $scratch 'unborn'
$output = Join-Path $scratch 'output'
$previousOutput = $env:GITHUB_OUTPUT

function Invoke-FixtureGit {
    & git @args
    if ($LASTEXITCODE -ne 0) { throw 'Fixture Git command failed.' }
}

function Assert-Selection([string]$Directory, [string]$Marker, [bool]$ExpectSuccess) {
    [IO.File]::WriteAllText($output, '')
    Push-Location $Directory
    try {
        $messages = @(& $pwsh -NoLogo -NoProfile -File $helper 2>&1) -join [Environment]::NewLine
        $status = $LASTEXITCODE
    } finally {
        Pop-Location
    }
    if (($status -eq 0) -ne $ExpectSuccess -or
        -not $messages.Contains($Marker) -or
        [IO.File]::ReadAllText($output) -ne '') {
        throw "Unexpected handoff outcome ($Marker): exit=$status, messages=$messages"
    }
}

try {
    New-Item -ItemType Directory -Force -Path $scratch | Out-Null
    $env:GITHUB_OUTPUT = $output
    Invoke-FixtureGit init -q --object-format=sha1 $source
    Invoke-FixtureGit -C $source -c user.name='CI Fixture' -c user.email=fixture@example.invalid -c commit.gpgsign=false commit -q --allow-empty -m 'First fixture commit'
    Invoke-FixtureGit -C $source -c user.name='CI Fixture' -c user.email=fixture@example.invalid -c commit.gpgsign=false commit -q --allow-empty -m 'Unrelated exact checkout'
    $sourceUri = [Uri]::new((Resolve-Path $source).Path, [UriKind]::Absolute).AbsoluteUri
    Invoke-FixtureGit clone -q --depth=1 -- $sourceUri $shallow
    if ((Invoke-FixtureGit -C $shallow rev-parse --is-shallow-repository) -cne 'true') {
        throw 'Fixture did not get a shallow checkout.'
    }
    Assert-Selection $shallow 'PINNED_ORIGIN_MISSING' $true
    if ((Invoke-FixtureGit -C $shallow rev-parse --verify 'FETCH_HEAD^{commit}') -cne
        (Invoke-FixtureGit -C $source rev-parse --verify 'HEAD^{commit}')) {
        throw 'The shallow fixture did not fetch its exact head before deciding.'
    }
    Assert-Selection $source 'PINNED_ORIGIN_MISSING' $true

    Invoke-FixtureGit init -q --object-format=sha1 $unborn
    Assert-Selection $unborn 'HEAD_UNAVAILABLE' $false
    Write-Host 'BEYGRAM_HANDOFF_SELECTION_FALLBACK_PASSED'
} finally {
    $env:GITHUB_OUTPUT = $previousOutput
    if (Test-Path -LiteralPath $scratch) { Remove-Item -LiteralPath $scratch -Recurse -Force }
}
# The last child exit is intentionally nonzero. Publish success only after
# all assertions and cleanup completed without throwing.
exit 0
