@echo off
setlocal
chcp 65001 > nul
set "PYTHONUNBUFFERED=1"
if not defined BEYGRAM_REPO_ROOT set "BEYGRAM_REPO_ROOT=%~dp0..\..\.."
if exist "C:\Program Files\Microsoft Visual Studio\2022\Preview\VC\Auxiliary\Build\vcvars64.bat" (
    call "C:\Program Files\Microsoft Visual Studio\2022\Preview\VC\Auxiliary\Build\vcvars64.bat" -vcvars_ver=14.44 10.0.26100.0 || exit /b 1
    set "PATH=C:\Program Files\Microsoft Visual Studio\2022\Preview\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;%PATH%"
) else (
    echo [ERROR] Update vcvars64.bat path in run_prepare_stage.cmd for this machine.
    exit /b 1
)
set "QT=6.12.1"
set "CMAKE_BUILD_PARALLEL_LEVEL=4"
set "CARGO_BUILD_JOBS=4"
set "SKIP_DUMPSYMS=1"
cd /d "%BEYGRAM_REPO_ROOT%" || exit /b 1
call "%BEYGRAM_REPO_ROOT%\Telegram\build\prepare\win.bat" %*
exit /b %errorlevel%
