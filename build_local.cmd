@echo off
setlocal

echo [*] Initializing Visual Studio Build Tools environment...
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x64

set "PATH=C:\Program Files\JetBrains\CLion 2026.1.1\bin\cmake\win\x64\bin;C:\Program Files\JetBrains\CLion 2026.1.1\bin\ninja\win\x64;%PATH%"

echo [*] Configuring CMake with Ninja generator...
cmake -B build_msvc -G Ninja -DMODULE=SmokeAPI -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS="/EHsc"

echo [*] Compiling SmokeAPI...
cmake --build build_msvc --target SmokeAPI

if %errorlevel% equ 0 (
    echo.
    echo ========================================================
    echo [SUCCESS] SmokeAPI compiled locally!
    echo Output DLL: %~dp0build_msvc\smoke_api64.dll
    echo ========================================================
    if exist "C:\Program Files (x86)\Steam\steamapps\common\Arma 3" (
        copy /y "%~dp0build_msvc\smoke_api64.dll" "C:\Program Files (x86)\Steam\steamapps\common\Arma 3\winmm.dll"
        echo [OK] Freshly compiled DLL copied to Arma 3 as winmm.dll!
    ) else if exist "D:\SteamLibrary\steamapps\common\Arma 3" (
        copy /y "%~dp0build_msvc\smoke_api64.dll" "D:\SteamLibrary\steamapps\common\Arma 3\winmm.dll"
        echo [OK] Freshly compiled DLL copied to Arma 3 as winmm.dll!
    )
) else (
    echo [ERROR] Build failed.
)
