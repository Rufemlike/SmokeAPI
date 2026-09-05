@echo off
setlocal

echo [*] Initializing Visual Studio Build Tools environment...
call "C:\Program Files\Microsoft Visual Studio\2022\Common7\Tools\VsDevCmd.bat" -arch=x64

set "PATH=C:\Program Files\JetBrains\CLion 2025.2.6.1\bin\cmake\win\x64\bin;C:\Program Files\JetBrains\CLion 2025.2.6.1\bin\ninja\win\x64;C:\Program Files\Microsoft Visual Studio\2022\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;C:\Program Files\Microsoft Visual Studio\2022\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%PATH%"

echo [*] Configuring CMake with Ninja generator...
cmake -B build_msvc -G Ninja -DMODULE=SmokeAPI -DCMAKE_BUILD_TYPE=Release

echo [*] Compiling SmokeAPI...
cmake --build build_msvc --target SmokeAPI

if %errorlevel% equ 0 (
    echo.
    echo ========================================================
    echo [SUCCESS] SmokeAPI compiled locally!
    echo Output DLL: %~dp0build_msvc\smoke_api64.dll
    echo ========================================================
    copy /y "%~dp0build_msvc\smoke_api64.dll" "D:\SteamLibrary\steamapps\common\Arma 3\winmm.dll"
    echo [OK] Freshly compiled DLL copied to Arma 3 as winmm.dll!
) else (
    echo [ERROR] Build failed.
)
