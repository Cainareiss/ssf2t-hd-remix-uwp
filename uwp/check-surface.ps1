param([string]$Runtime = "$PSScriptRoot/../out/rexglue-uwp")
$ErrorActionPreference = 'Stop'
$Runtime = (Resolve-Path $Runtime).Path
$cppwinrt = Join-Path $env:WindowsSdkDir "Include/$($env:WindowsSDKVersion.TrimEnd('\'))/cppwinrt"
$out = "$PSScriptRoot/../out/uwp-surface-check"
New-Item -ItemType Directory -Force $out | Out-Null
Push-Location $out
try {
    & cl /nologo /std:c++20 /EHsc /MD /utf-8 /DNOMINMAX /DWINAPI_FAMILY=WINAPI_FAMILY_APP "/I$Runtime/include" "/I$cppwinrt" /LD "$Runtime/src/ui/surface_win.cpp" "$PSScriptRoot/corewindow-compile.cpp" /link /APPCONTAINER /SUBSYSTEM:WINDOWS /OPT:NOREF windowsapp.lib dxgi.lib d3d12.lib /OUT:corewindow-check.dll
    if ($LASTEXITCODE) { throw 'CoreWindow surface did not compile/link for UWP.' }
    $deps = "$Runtime/../rexglue-upstream/thirdparty"
    $clang = Join-Path $env:VSINSTALLDIR 'VC/Tools/Llvm/x64/bin/clang-cl.exe'
    & $clang /nologo /std:c++latest /clang:-march=x86-64-v2 /EHsc /MD /utf-8 /DNOMINMAX /DWINAPI_FAMILY=WINAPI_FAMILY_APP "/I$Runtime/include" "/I$cppwinrt" "/I$deps/fmt/include" "/I$deps/spdlog/include" "/I$deps/simde" /c "$PSScriptRoot/runtime/window_winrt.cpp" "$PSScriptRoot/runtime/windowed_app_main_winrt.cpp" "$Runtime/src/input/xinput/xinput_input_driver.cpp" "$Runtime/src/audio/uwp/xaudio2_system.cpp"
    if ($LASTEXITCODE) { throw 'Native runtime window/entry point did not compile for UWP.' }
    & $clang /nologo /std:c++latest /clang:-march=x86-64-v2 /EHsc /MD /DNOMINMAX /DWINAPI_FAMILY=WINAPI_FAMILY_APP /DSSF2T_TITLE_UPDATE_IMAGE=0 "/I$Runtime/include" "/I$cppwinrt" "/I$deps/fmt/include" "/I$deps/spdlog/include" "/I$deps/simde" "/I$deps/imgui" "/I$PSScriptRoot/../src" /c "$PSScriptRoot/game/main.cpp"
    if ($LASTEXITCODE) { throw 'Native SSF2T game host did not compile for UWP.' }
    # This behavioral probe runs unpackaged on the CI host. The actual UWP
    # objects above keep Store CRT libraries; the probe needs the desktop CRT.
    $storeLibraries = $env:LIB
    try {
        $env:LIB = $env:LIB -replace '[\\/]lib[\\/]x64[\\/]store', '\lib\x64'
        & $clang /nologo /std:c++20 /EHsc /MD /DNOMINMAX /DWINAPI_FAMILY=WINAPI_FAMILY_APP "/I$Runtime/include" "$PSScriptRoot/kernel-compat-check.cpp" /Fekernel-compat-check.exe /link windowsapp.lib
        if ($LASTEXITCODE) { throw 'Kernel compatibility check did not compile.' }
    } finally { $env:LIB = $storeLibraries }
    & ./kernel-compat-check.exe
    if ($LASTEXITCODE) { throw "Kernel compatibility behavior failed on the Windows CI host: $LASTEXITCODE" }
} finally { Pop-Location }
