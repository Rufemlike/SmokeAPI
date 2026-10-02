call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars32.bat"
set "PATH=C:\Program Files\JetBrains\CLion 2026.1.1\bin\cmake\win\x64\bin;C:\Program Files\JetBrains\CLion 2026.1.1\bin\ninja\win\x64;%PATH%"
cmake -B build_msvc_32 -G Ninja -DCMAKE_BUILD_TYPE=Release -DMODULE=SmokeAPI -DCMAKE_CXX_FLAGS="/EHsc"
cmake --build build_msvc_32 --target SmokeAPI
