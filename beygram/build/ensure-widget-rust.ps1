# Fresh compile VMs restore built libraries, not Rust's local package store.
$ErrorActionPreference = 'Stop'
if (-not $env:GITHUB_ENV) { throw 'This Rust setup is for a trusted hosted workflow.' }
$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$prepare = Join-Path $repo 'Telegram\build\prepare\prepare.py'
$pattern = "^rustToolchain = '([0-9]+\.[0-9]+\.[0-9]+)'$"
$pin = Select-String -LiteralPath $prepare -Pattern $pattern
if (@($pin).Count -ne 1) { throw 'No unique pinned Rust toolchain in Windows preparation.' }
$toolchain = $pin.Matches[0].Groups[1].Value + '-x86_64-pc-windows-msvc'
$rustup = (Get-Command rustup.exe -ErrorAction Stop).Source
& $rustup toolchain install $toolchain --profile minimal --component rust-src
if ($LASTEXITCODE -ne 0) { throw 'Could not install the pinned Rust compiler and rust-src.' }
$sysroot = & $rustup run $toolchain rustc --print sysroot
if ($LASTEXITCODE -ne 0 -or -not $sysroot -or
    -not (Test-Path -LiteralPath (Join-Path $sysroot 'lib\rustlib\src\rust\library\Cargo.lock') -PathType Leaf)) {
    throw 'Pinned toolchain lacks the rust-src inputs that build-std resolves.'
}
$cargo = (Get-Command cargo.exe -ErrorAction Stop).Source
& $cargo "+$toolchain" --version
if ($LASTEXITCODE -ne 0) { throw 'The hosted Cargo proxy cannot select the pin.' }
${env:RUSTUP_TOOLCHAIN} = $toolchain
"RUSTUP_TOOLCHAIN=$toolchain" >> $env:GITHUB_ENV
