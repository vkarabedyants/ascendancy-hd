# Сборка HD-движка. Все инструменты лежат рядом, в систему ничего не ставится.
#   hd\build.ps1            собрать игру
#   hd\build.ps1 -Tests     собрать игру и тесты
#   hd\build.ps1 -Out base  собрать в hd\build\base
param([switch]$Tests, [string]$Out = 'release', [int]$Jobs = 10)
$ErrorActionPreference = 'Stop'
$hd = $PSScriptRoot
$bin = Join-Path $hd "build\$Out"
$env:PATH = "$hd\toolchain\llvm-mingw\bin;$hd\toolchain\cmake\bin;$hd\toolchain\ninja;$env:PATH"
$f = { param($p) $p -replace '\\', '/' }
if (-not (Test-Path "$bin\build.ninja")) {
  & cmake -G Ninja -S (& $f "$hd\engine") -B (& $f $bin) -DCMAKE_BUILD_TYPE=Release `
    "-DCMAKE_C_COMPILER=$(& $f "$hd\toolchain\llvm-mingw\bin\x86_64-w64-mingw32-clang.exe")" `
    "-DCMAKE_CXX_COMPILER=$(& $f "$hd\toolchain\llvm-mingw\bin\x86_64-w64-mingw32-clang++.exe")" `
    '-DCMAKE_RC_COMPILER=x86_64-w64-mingw32-windres' `
    "-DFETCHCONTENT_SOURCE_DIR_SDL3=$(& $f "$hd\deps\sdl")" `
    "-DFETCHCONTENT_SOURCE_DIR_CATCH2=$(& $f "$hd\deps\catch2")" `
    "-DOA_WINDOWS_ICON=$(& $f "$hd\engine\packaging\icon\icon.ico")" | Out-Host
  if ($LASTEXITCODE) { exit $LASTEXITCODE }
}
$targets = @('open_ascendance'); if ($Tests) { $targets += 'oa_tests', 'oa_game_tests' }
& ninja -C (& $f $bin) -k 0 -j $Jobs @targets
exit $LASTEXITCODE
