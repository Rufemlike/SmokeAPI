<#
.SYNOPSIS
    Compiles steamworks_parser.exe using MinGW GCC/G++.
#>

[CmdletBinding()]
param ()

$ErrorActionPreference = "Stop"

$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$buildDir = Join-Path $repoRoot "build"
if (-not (Test-Path $buildDir)) {
    New-Item -ItemType Directory -Force -Path $buildDir | Out-Null
}

Write-Host "Compiling steamworks_parser.exe..." -ForegroundColor Cyan

# 1. C components (tree-sitter)
gcc -c -O3 -I "D:/.cache/cmake/cpm/tree-sitter/fc0e/lib/include" -I "D:/.cache/cmake/cpm/tree-sitter/fc0e/lib/src" "D:/.cache/cmake/cpm/tree-sitter/fc0e/lib/src/lib.c" -o "$buildDir/tree-sitter.o"
gcc -c -O3 -I "D:/.cache/cmake/cpm/tree-sitter/fc0e/lib/include" -I "D:/.cache/cmake/cpm/tree-sitter-cpp/66d2/src" "D:/.cache/cmake/cpm/tree-sitter-cpp/66d2/src/parser.c" -o "$buildDir/ts-parser.o"
gcc -c -O3 -I "D:/.cache/cmake/cpm/tree-sitter/fc0e/lib/include" -I "D:/.cache/cmake/cpm/tree-sitter-cpp/66d2/src" "D:/.cache/cmake/cpm/tree-sitter-cpp/66d2/src/scanner.c" -o "$buildDir/ts-scanner.o"

# 2. KoalaBox components
$incCommon = "-I `"$repoRoot/KoalaBox/include`" -I `"D:/.cache/cmake/cpm/spdlog/42d4/include`" -include `"$repoRoot/KoalaBox/src/pch.hpp`""
g++ -std=c++23 -O3 -c $incCommon "$repoRoot/KoalaBox/src/io.cpp" -o "$buildDir/io.o"
g++ -std=c++23 -O3 -c $incCommon "$repoRoot/KoalaBox/src/path.cpp" -o "$buildDir/path.o"
g++ -std=c++23 -O3 -c $incCommon -I "D:/.cache/cmake/cpm/utfcpp/9885/source" "$repoRoot/KoalaBox/src/path_win.cpp" -o "$buildDir/path_win.o"
g++ -std=c++23 -O3 -c $incCommon "$repoRoot/KoalaBox/src/str.cpp" -o "$buildDir/str.o"
g++ -std=c++23 -O3 -c $incCommon "$repoRoot/KoalaBox/src/str_win.cpp" -o "$buildDir/str_win.o"
g++ -std=c++23 -O3 -c -DSPDLOG_WCHAR_FILENAMES -DSPDLOG_WCHAR_TO_UTF8_SUPPORT $incCommon "$repoRoot/KoalaBox/src/logger.cpp" -o "$buildDir/logger.o"
g++ -std=c++23 -O3 -c -DSPDLOG_WCHAR_FILENAMES -DSPDLOG_WCHAR_TO_UTF8_SUPPORT $incCommon -I "$repoRoot/KoalaBox/tools/lib/include" -I "D:/.cache/cmake/cpm/cpp-tree-sitter/b845/include" -I "D:/.cache/cmake/cpm/tree-sitter/fc0e/lib/include" "$repoRoot/KoalaBox/tools/lib/src/parser.cpp" -o "$buildDir/parser.o"

# 3. steamworks_parser.cpp
g++ -std=c++23 -O3 -c -DSPDLOG_WCHAR_FILENAMES -DSPDLOG_WCHAR_TO_UTF8_SUPPORT -I "$repoRoot/KoalaBox/include" -I "$repoRoot/KoalaBox/tools/lib/include" -I "D:/.cache/cmake/cpm/bs_thread_pool/ab0b/include" -I "D:/.cache/cmake/cpm/cpp-tree-sitter/b845/include" -I "D:/.cache/cmake/cpm/tree-sitter/fc0e/lib/include" -I "D:/.cache/cmake/cpm/json/b88c/include" -I "D:/.cache/cmake/cpm/spdlog/42d4/include" -include "$repoRoot/KoalaBox/src/pch.hpp" "$repoRoot/tools/src/steamworks_parser.cpp" -o "$buildDir/steamworks_parser.o"

# 4. Link
g++ -municode "$buildDir/steamworks_parser.o" "$buildDir/parser.o" "$buildDir/logger.o" "$buildDir/io.o" "$buildDir/path.o" "$buildDir/path_win.o" "$buildDir/str.o" "$buildDir/str_win.o" "$buildDir/tree-sitter.o" "$buildDir/ts-parser.o" "$buildDir/ts-scanner.o" -lpsapi -o "$buildDir/steamworks_parser.exe"

Write-Host "Build complete: $buildDir\steamworks_parser.exe" -ForegroundColor Green
