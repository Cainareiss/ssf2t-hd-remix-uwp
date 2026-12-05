# Run in an x64 UWP Visual Studio 2022 developer shell with the Windows 10/11 SDK.
param([int]$Revision = 1, [string]$NativeBinaries = "")
$ErrorActionPreference = 'Stop'
if ($Revision -lt 1 -or $Revision -gt 65535) { throw "Invalid revision: $Revision" }
$root = (Resolve-Path "$PSScriptRoot/..").Path
$native = ![string]::IsNullOrWhiteSpace($NativeBinaries)
$out = if ($native) { "$root/out/uwp-native" } else { "$root/out/uwp" }
$stage = "$out/stage"
$kit = "$out/kit"
New-Item -ItemType Directory -Force "$stage/Assets","$kit/Dependencies/x64","$out/obj" | Out-Null
$version = if ($native) { "0.2.0.$Revision" } else { "0.1.0.$Revision" }
$sdk = Join-Path $env:WindowsSdkDir "bin/$($env:WindowsSDKVersion.TrimEnd('\'))/x64"
$cppwinrt = Join-Path $env:WindowsSdkDir "Include/$($env:WindowsSDKVersion.TrimEnd('\'))/cppwinrt"
if ($native) {
    $NativeBinaries = (Resolve-Path $NativeBinaries).Path
    foreach ($required in @('ssf2t_uwp.exe', 'rexruntime.dll', 'rexgpu-xenos.dll')) {
        if (!(Test-Path "$NativeBinaries/$required" -PathType Leaf)) {
            throw "Native game package requires $required; no diagnostic fallback is permitted."
        }
    }
    & "$PSScriptRoot/check-binaries.ps1" -Directory $NativeBinaries
    Copy-Item "$NativeBinaries/ssf2t_uwp.exe" "$stage/SSF2T-UWP.exe"
    Copy-Item "$NativeBinaries/rexruntime.dll", "$NativeBinaries/rexgpu-xenos.dll" $stage
} else {
$files = @('uwp/app.cpp','src/port_folder.cpp','src/game_files.cpp','src/stfs.cpp','src/localization/game_text.cpp',
    'src/localization/ui_text.cpp')
Push-Location "$out/obj"
try {
    # The project's generated translation tables exceed MSVC's per-literal limit.
    $clang = Join-Path $env:VSINSTALLDIR 'VC/Tools/Llvm/x64/bin/clang-cl.exe'
    & $clang /nologo /std:c++20 /MD /O2 /utf-8 /DWINAPI_FAMILY=WINAPI_FAMILY_APP "/I$root/src" /c "$root/src/localization/pt_br_game_text.cpp" "$root/src/localization/pt_br_ui_text.cpp"
    if ($LASTEXITCODE) { throw 'Failed to compile translation tables.' }
    $sources = $files | ForEach-Object { Join-Path $root $_ }
    & cl /nologo /std:c++20 /EHsc /bigobj /O2 /Gy /MD /utf-8 /DUNICODE /D_UNICODE /DNOMINMAX /DWINAPI_FAMILY=WINAPI_FAMILY_APP /DSSF2T_TITLE_UPDATE_IMAGE=0 "/I$root/src" "/I$cppwinrt" $sources pt_br_game_text.obj pt_br_ui_text.obj /link /SUBSYSTEM:WINDOWS /APPCONTAINER /OPT:REF windowsapp.lib d3d12.lib "/OUT:$stage/SSF2T-UWP.exe"
    if ($LASTEXITCODE) { throw 'UWP compilation or linking failed.' }
} finally { Pop-Location }
}
Add-Type -AssemblyName System.Drawing
$bitmap = [Drawing.Bitmap]::new("$root/packaging/icons/app-icon-256.png")
try {
    foreach ($logo in @{StoreLogo=50; Logo44=44; Logo150=150}.GetEnumerator()) {
        $size = [Drawing.Size]::new($logo.Value,$logo.Value)
        $resized = [Drawing.Bitmap]::new($bitmap,$size)
        try { $resized.Save("$stage/Assets/$($logo.Key).png",[Drawing.Imaging.ImageFormat]::Png) }
        finally { $resized.Dispose() }
    }
} finally { $bitmap.Dispose() }
[xml]$manifest = Get-Content "$PSScriptRoot/AppxManifest.xml" -Raw -Encoding utf8
$manifest.Package.Identity.Version = $version
if ($native) {
    $manifest.Package.Properties.DisplayName = "SSF2T HD Remix - Experimental"
    $visual = $manifest.Package.Applications.Application.VisualElements
    $visual.DisplayName = "SSF2T HD Remix - Experimental"
    $visual.Description = "Port nativo experimental del juego base 0.0.1.3"
    $manifest.Package.Resources.Resource.Language = "es-ES"
}
$manifest.Save("$stage/AppxManifest.xml")
Copy-Item "$root/LICENSE" "$stage/LICENSE.txt"
$kind = if ($native) { "Experimental" } else { "Diagnostico" }
$msix = "$kit/SSF2T-UWP-$kind-$version-x64.msix"
& "$sdk/makeappx.exe" pack /d $stage /p $msix /o
if ($LASTEXITCODE) { throw 'MSIX validation failed.' }
$cert = New-SelfSignedCertificate -Type Custom -Subject 'CN=Cainareiss.SSF2T.Test' -KeyUsage DigitalSignature -KeyAlgorithm RSA -KeyLength 2048 -HashAlgorithm SHA256 -CertStoreLocation Cert:\CurrentUser\My -TextExtension @('2.5.29.37={text}1.3.6.1.5.5.7.3.3','2.5.29.19={text}')
try {
    Export-Certificate -Cert $cert -FilePath "$kit/SSF2T-UWP-Test.cer" | Out-Null
    & "$sdk/signtool.exe" sign /fd SHA256 /s My /sha1 $cert.Thumbprint $msix
    if ($LASTEXITCODE) { throw 'MSIX signing failed.' }
    Import-Certificate -FilePath "$kit/SSF2T-UWP-Test.cer" -CertStoreLocation Cert:\LocalMachine\TrustedPeople | Out-Null
    & "$sdk/signtool.exe" verify /pa $msix
    if ($LASTEXITCODE) { throw 'MSIX signature verification failed.' }
} finally {
    Remove-Item "Cert:\CurrentUser\My\$($cert.Thumbprint)" -ErrorAction SilentlyContinue
    Remove-Item "Cert:\LocalMachine\TrustedPeople\$($cert.Thumbprint)" -ErrorAction SilentlyContinue
}
$vclibs = Get-ChildItem "$env:VSINSTALLDIR/VC/Redist/MSVC" -Recurse -Filter 'Microsoft.VCLibs.x64.14.00.appx' |
    Where-Object FullName -NotMatch '[\\/]Debug[\\/]' | Select-Object -First 1
if (!$vclibs) { $vclibs=Get-Item "${env:ProgramFiles(x86)}/Microsoft SDKs/Windows Kits/10/ExtensionSDKs/Microsoft.VCLibs/14.0/Appx/Retail/x64/Microsoft.VCLibs.x64.14.00.appx" }
Copy-Item $vclibs.FullName "$kit/Dependencies/x64/"
Copy-Item "$PSScriptRoot/README.md" "$kit/"
