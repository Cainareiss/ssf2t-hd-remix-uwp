param([string]$Runtime = "$PSScriptRoot/../out/rexglue-uwp")
$ErrorActionPreference = 'Stop'
$Runtime = (Resolve-Path $Runtime).Path
$env:PATH = "$env:VSINSTALLDIR/VC/Tools/Llvm/x64/bin;$env:PATH"
$build = "$Runtime/out/build/uwp-x64"
& cmake -S $Runtime -B $build -G Ninja -DCMAKE_SYSTEM_NAME=WindowsStore -DCMAKE_SYSTEM_VERSION=10.0 -DCMAKE_SYSTEM_PROCESSOR=AMD64 -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Release '-DCMAKE_C_STANDARD_LIBRARIES=-lwindowsapp -lruntimeobject' '-DCMAKE_CXX_STANDARD_LIBRARIES=-lwindowsapp -lruntimeobject' '-DCMAKE_EXE_LINKER_FLAGS=-Xlinker /APPCONTAINER -Xlinker /DEFAULTLIB:windowsapp.lib -Xlinker /DEFAULTLIB:runtimeobject.lib' '-DCMAKE_SHARED_LINKER_FLAGS=-Xlinker /APPCONTAINER -Xlinker /DEFAULTLIB:windowsapp.lib -Xlinker /DEFAULTLIB:runtimeobject.lib'  '-DCMAKE_C_FLAGS=-march=x86-64-v2 -DWINAPI_FAMILY=WINAPI_FAMILY_APP' '-DCMAKE_CXX_FLAGS=-march=x86-64-v2 -DWINAPI_FAMILY=WINAPI_FAMILY_APP' -DREXGLUE_USE_D3D12=ON -DREXGLUE_USE_VULKAN=OFF -DREXGLUE_ENABLE_TRACY=OFF -DREXGLUE_ENABLE_PERF_COUNTERS=OFF -DREXGLUE_BUILD_TESTS=OFF
if ($LASTEXITCODE) { throw 'UWP runtime configuration failed.' }
& cmake --build $build --target rexruntime rexgpu-xenos --parallel 4 -- -k 0
if ($LASTEXITCODE) { throw 'UWP runtime build failed.' }
