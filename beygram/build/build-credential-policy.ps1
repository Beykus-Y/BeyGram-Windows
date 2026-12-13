# Validate resolved values without printing them or invoking the toolchain.
function Assert-BeyGramBuildCredentials {
    param(
        [AllowEmptyString()][string]$ApiId = '',
        [AllowEmptyString()][string]$ApiHash = '',
        [switch]$UseTestCredentials,
        [switch]$SkipPackage,
        [switch]$Hosted,
        [switch]$NoApplication
    )

    if ($UseTestCredentials -and ($Hosted -or -not $SkipPackage -or $NoApplication)) {
        throw 'Public test credentials require a local app build with -SkipPackage.'
    }
    if ($NoApplication -or $UseTestCredentials) {
        return
    }
    if ($ApiId -cnotmatch '^[1-9]\d{0,9}$' -or $ApiHash -cnotmatch '^[0-9a-fA-F]{32}$') {
        throw 'Supply a valid Telegram API ID and hash for the application build.'
    }
    if ($ApiId -ceq '17349' -or $ApiHash -ieq '344583e45741c457fe1862106095a5eb') {
        throw 'Public test credentials cannot be supplied as application credentials.'
    }
}
