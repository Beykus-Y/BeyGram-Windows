$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot '../build-credential-policy.ps1')

# Documented public test-only identifiers; no credential lookup or network.
$testId = '17349'
$testHash = '344583e45741c457fe1862106095a5eb'
$dummyHash = '00000000000000000000000000000001'
function Expect-Rejection([scriptblock]$Action, [string]$Expected) {
    try {
        & $Action
    } catch {
        if ($_.Exception.Message -notlike "*$Expected*") { throw }
        return
    }
    throw "Policy did not reject: $Expected"
}

Expect-Rejection { Assert-BeyGramBuildCredentials -ApiId $testId -ApiHash $dummyHash } 'Public test credentials'
Expect-Rejection { Assert-BeyGramBuildCredentials -ApiId 99 -ApiHash ($testHash.ToUpperInvariant()) -Hosted } 'Public test credentials'
Expect-Rejection { Assert-BeyGramBuildCredentials -UseTestCredentials } 'local app build with -SkipPackage'
Expect-Rejection { Assert-BeyGramBuildCredentials -UseTestCredentials -Hosted -SkipPackage } 'local app build with -SkipPackage'
Expect-Rejection { Assert-BeyGramBuildCredentials -UseTestCredentials -NoApplication -SkipPackage } 'local app build with -SkipPackage'
Expect-Rejection { Assert-BeyGramBuildCredentials -ApiId 99 -ApiHash bad } 'valid Telegram API'
Assert-BeyGramBuildCredentials -NoApplication -Hosted
Assert-BeyGramBuildCredentials -UseTestCredentials -SkipPackage
Assert-BeyGramBuildCredentials -ApiId 99 -ApiHash $dummyHash -Hosted

# Exercise the real entry point using values that must be rejected before
# reaching Visual Studio, regardless of explicit args vs. env defaults.
$script = Join-Path $PSScriptRoot '../build-windows.ps1'
$oldId, $oldHash, $oldHosted = $env:BEYGRAM_API_ID, $env:BEYGRAM_API_HASH, $env:GITHUB_ACTIONS
try {
    $env:BEYGRAM_API_ID = $testId
    $env:BEYGRAM_API_HASH = $testHash
    $env:GITHUB_ACTIONS = 'true'
    Expect-Rejection { & $script -PortableOnly } 'Public test credentials'
    $env:BEYGRAM_API_ID = ''
    $env:BEYGRAM_API_HASH = ''
    Expect-Rejection { & $script -PortableOnly -ApiId 99 -ApiHash $testHash } 'Public test credentials'
} finally {
    $env:BEYGRAM_API_ID = $oldId
    $env:BEYGRAM_API_HASH = $oldHash
    $env:GITHUB_ACTIONS = $oldHosted
}
Write-Host 'BEYGRAM_BUILD_CREDENTIAL_POLICY_PASSED'
