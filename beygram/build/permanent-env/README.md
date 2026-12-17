# BeyGram Windows — Постоянное сборочное окружение

`D:\Agents\Beygram_Desktop_Compile` — постоянное сборочное окружение для **BeyGram Windows 2.0** и всех последующих версий клиента.

## Структура каталогов

- `Libraries\win64\` — все собранные C/C++/Rust-зависимости, включая патченный статический **Qt 6.12.1** (`Qt-6.12.1`), `tg_owt`, `tde2e`, `tdesktop_rust`, `ffmpeg`, `openssl3`, `tg_angle`, `openal-soft`, `breakpad`, `opus`, `dav1d`, `libvpx`, `openh264`, `libavif`, `libheif`, `libjxl`, `libwebp`, `liblcms2`, `mozjpeg`, `zlib`, `lzma`, `rnnoise`, `regex`.
- `ThirdParty\` — сборочные инструменты (`msys64`, `python`, `rust` `1.96.1`, `jom`, `gyp`, `NuGet`).
- `Build\` — постоянное дерево сборки CMake (`CMakeCache.txt`, `.vcxproj`, `.obj` и выходные бинарники) для инкрементальной пересборки.
- `Cache\` — кэши компиляции и зависимостей.
- `Downloads\` — скачанные архивы и исходники зависимостей.
- `Scripts\` — воспроизводимые скрипты подготовки (`run_prepare_stage.cmd`) и сборки (`build-beygram.ps1`).
- `Logs\` — журналы подготовки зависимостей, конфигурации CMake и компиляции/линковки.
- `Artifacts\` — готовые сборки (`BeyGram-<version>-win64\` и `BeyGram-<version>-win64-portable.zip`).

### NTFS Junctions

Для совместимости с системой сборки Telegram Desktop созданы следующие NTFS junctions:
- `D:\Agents\Libraries` -> `D:\Agents\Beygram_Desktop_Compile\Libraries`
- `D:\Agents\ThirdParty` -> `D:\Agents\Beygram_Desktop_Compile\ThirdParty`
- `D:\Agents\Beygram_Windows\out` -> `D:\Agents\Beygram_Desktop_Compile\Build`

## Инструменты и версии

- **ОС / SDK**: Windows 11 x64, Windows SDK `10.0.26100.0`
- **Компилятор**: Visual Studio 2022 Preview (`v17.14`), MSVC `14.44` (`19.44.35216.0`), toolset `v143`
- **Qt**: `6.12.1` (статическая сборка Debug + Release/RelWithDebInfo с патчами `patches` `9fe617ab53` и `qt6_windows7` `1cfa76d15e`)
- **Rust**: `1.96.1` (`x86_64-win7-windows-msvc` с `rust-src`)
- **Секреты**: загружаются из `D:\Agents\Beygram_Desktop\.env` во время сборки через переменные окружения и маскируются в логах.

## Команды сборки

Инкрементальная сборка Release под ограничениями ресурсов (10 CPU, 14 GiB RAM, `BelowNormal`, `/MP2`, `/p:VcpkgEnabled=false`, no-PDB профиль линковки через `Scripts\serial-cl.targets`):

```powershell
powershell -ExecutionPolicy Bypass -File D:\Agents\Beygram_Desktop_Compile\Scripts\build-beygram.ps1 -MaxCpus 10 -MaxMemoryGb 14 -MsbuildMaxCpuCount 1 -ClMpCount 2
```

- `/p:VcpkgEnabled=false` и `<VcpkgEnabled>false</VcpkgEnabled>` в `serial-cl.targets` отключают глобальную интеграцию vcpkg в MSBuild, исключая подмену статического `zlib` (`libzs.lib`) на динамический `zlib1.dll`.

Пропуск повторной конфигурации CMake (быстрая инкрементальная пересборка изменённых `.cpp`):

```powershell
powershell -ExecutionPolicy Bypass -File D:\Agents\Beygram_Desktop_Compile\Scripts\build-beygram.ps1 -MaxCpus 10 -MaxMemoryGb 14 -MsbuildMaxCpuCount 1 -ClMpCount 2 -SkipConfigure
```

- Для оффлайн-развёртывания `Microsoft.Web.WebView2.1.0.1901.177` скрипт автоматически копирует пакет из локального NuGet-кэша в `Build\packages\Microsoft.Web.WebView2`.

Сборка отдельной стадии зависимостей:

```powershell
& D:\Agents\Beygram_Windows\beygram\build\run-capped-build.ps1 -MaxCpus 10 -MaxMemoryGb 10 -CommandLine '""D:\Agents\Beygram_Desktop_Compile\Scripts\run_prepare_stage.cmd" silent <stage>"'
```

## Правила обслуживания окружения

1. **ЗАПРЕЩЕНО** удалять `Libraries\`, `ThirdParty\`, `Build\`, `Cache\`, `Downloads\`, объектные файлы `.obj` и `CMakeCache.txt` после сборки — они обеспечивают инкрементальность.
2. **ЗАПРЕЩЕНО** запускать сборку без `run-capped-build.ps1` или превышать лимиты `10 CPU / 10 GiB RAM / BelowNormal`, если запущена игровая сессия.
3. **ЗАПРЕЩЕНО** коммитить или выводить в логи значения из `D:\Agents\Beygram_Desktop\.env`.
4. **ЗАПРЕЩЕНО** изменять исходную резервную копию `D:\F_Stage2_Preserved\BeyGram`.
