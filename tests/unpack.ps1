param([Parameter(Mandatory)][string]$Source, [Parameter(Mandatory)][string]$Destination,
    [string]$CoreBuild)
$ErrorActionPreference = 'Stop'
$archives = @(Get-ChildItem -LiteralPath $Source -File -Filter '*.zip')
if ($archives.Count -ne 1 -or $archives[0].Name -notmatch '^ROMGarden-v(\d+\.\d+\.\d+)-Windows-x64\.zip$') {
    throw 'Expected exactly one versioned ROMGarden ZIP.'
}
$version = $Matches[1]
$zip = $archives[0]
$expected = (Get-Content -LiteralPath ($zip.FullName + '.sha256') -Raw).Trim()
$hash = (Get-FileHash -LiteralPath $zip.FullName -Algorithm SHA256).Hash
if ($expected -ne "$hash  $($zip.Name)") { throw 'ZIP checksum or filename mismatch.' }
if (Test-Path -LiteralPath $Destination) { throw 'Extract to a new directory.' }
Expand-Archive -LiteralPath $zip.FullName -DestinationPath $Destination
foreach ($file in 'ROMGarden.exe','ROMGarden.Player.exe') {
    $info = (Get-Item -LiteralPath (Join-Path $Destination $file)).VersionInfo
    if ($info.ProductVersion -ne $version -or $info.FileVersion -ne $version -or $info.OriginalFilename -ne $file) {
        throw "Unexpected version metadata for $file"
    }
}
foreach ($file in 'LICENSE.txt','QUICKSTART.txt','Cores/mgba_libretro.dll','SDL3.dll','platforms/qwindows.dll',
    'Cores/melondsds_libretro.dll','Licenses/melondsds-LICENSE.txt',
    'CoreSource/melonds-ds/CMakeLists.txt','CoreSource/melonds-ds/src/libretro/core/core.cpp',
    'CoreSource/melonds-ds/LICENSE','PlayerSource/cmake/MelonDS.cmake','PlayerSource/cmake/MelonSources.cmake',
    'PlayerSource/cmake/BuildMelon.cmake',
    'Licenses/THIRD_PARTY.md','Licenses/GPL-3.0-only.txt','Licenses/LGPL-3.0-only.txt',
    'Licenses/PLAYER-LICENSE.txt','PlayerSource/PLAYER-LICENSE.txt','PlayerSource/CMakeLists.txt',
    'PlayerSource/licenses/GPL-3.0-only.txt','PlayerSource/src/player/main.cpp',
    'PlayerSource/assets/player.ico','PlayerSource/assets/player_icon.py',
    'PlayerSource/src/shared/game_lock.hpp','PlayerSource/src/shared/save_size.hpp',
    'Licenses/mGBA.txt','Licenses/json.txt','Licenses/SDL3.txt','Licenses/libretro.h',
    'Licenses/qtbase-6.8.3.spdx','Licenses/qtdeclarative-6.8.3.spdx','Licenses/qtsvg-6.8.3.spdx') {
    if (!(Get-Item -LiteralPath (Join-Path $Destination $file)).Length) { throw "Empty file $file" }
}
$coreHash = (Get-FileHash "$Destination/Cores/melondsds_libretro.dll").Hash
if ($coreHash -eq 'C7E6B58C667075A2A9868F2C3BA7A98E24200410A6DA3051A7C555F1F0EEF8EF') {
    throw 'Packaged the old prebuilt DS runtime'
}
if ($CoreBuild) {
    if ($coreHash -ne (Get-FileHash "$CoreBuild/src/libretro/melondsds_libretro.dll").Hash) {
        throw 'DS runtime does not match the source build'
    }
    $buildPath = (Resolve-Path -LiteralPath $CoreBuild).Path.Replace('\','/')
    $dll = [IO.File]::ReadAllBytes((Resolve-Path "$Destination/Cores/melondsds_libretro.dll").Path)
    if ([Text.Encoding]::UTF8.GetString($dll).Replace('\','/').Contains($buildPath)) {
        throw 'DS runtime exposes the local build path'
    }
    if ((Get-FileHash "$Destination/Licenses/melondsds-LICENSE.txt").Hash -ne
        (Get-FileHash "$CoreBuild/melondsds-LICENSE.txt").Hash) {
        throw 'DS notices do not match the source build'
    }
}
if (Test-Path "$Destination/Cores/skyemu_libretro.dll") { throw 'Obsolete DS core bundled' }
$manifest = Get-Content "$Destination/PlayerSource/cmake/MelonSources.cmake" -Raw
$pins = [regex]::Matches($manifest,'melon_source\((\S+) \S+ \S+\s+([0-9a-f]{64})\)')
if ($pins.Count -ne 11) { throw 'Incomplete DS source manifest' }
foreach ($pin in $pins) {
    $sourceZip = Join-Path $Destination ("CoreSource/dependencies/" + $pin.Groups[1].Value + ".zip")
    if ((Get-FileHash -LiteralPath $sourceZip).Hash -ne $pin.Groups[2].Value) {
        throw "Incorrect DS dependency source $sourceZip"
    }
}
foreach ($excluded in 'src/launcher','assets/library.ico','assets/icons.py','cmake/Launcher.cmake') {
    if (Test-Path -LiteralPath (Join-Path $Destination "PlayerSource/$excluded")) {
        throw "Launcher material in Player source package: $excluded"
    }
}
& "$PSScriptRoot/notices.ps1" $Destination
Write-Host "Verified $($zip.Name) SHA256 $hash"
