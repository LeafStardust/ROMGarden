param([Parameter(Mandatory)][string]$Package, [string]$QtSdk)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path -LiteralPath $Package).Path
foreach ($file in 'Licenses/inih.txt','Licenses/blip_buf-LGPL-2.1.txt','Licenses/mGBA-components.txt',
    'Licenses/mGBA.txt','Licenses/SDL3.txt','Licenses/json.txt','Licenses/libretro.h',
    'Licenses/LGPL-3.0-only.txt','Licenses/GPL-3.0-only.txt','Licenses/THIRD_PARTY.md',
    'CoreSource/mgba/CMakeLists.txt','CoreSource/mgba/src/platform/test/CMakeLists.txt',
    'CoreSource/mgba/src/platform/libretro/libretro.c','CoreSource/mgba/src/third-party/inih/ini.c',
    'CoreSource/mgba/src/third-party/blip_buf/blip_buf.c') {
    if (!(Get-Item -LiteralPath (Join-Path $root $file)).Length) { throw "Empty notice or source: $file" }
}
$qt = @{
    qtbase = '56001b905601bb9023d399f3ba780d7fa940f3e4861e496a7c490331f49e0b80'
    qtdeclarative = '1f03a2b8f5588b4face7da87926e9b2c1372b3a32157c52df07a75067a9db1af'
    qtsvg = '35eb516460f00f264eb504baa253432384351cf23fb9980a5857190e8deef438'
}
$allowed = @{}
foreach ($module in $qt.Keys) {
    $source = Join-Path $root "QtSource/$module-everywhere-src-6.8.3.tar.xz"
    if ((Get-FileHash -LiteralPath $source).Hash -ne $qt[$module]) { throw "Unexpected $module source" }
    $dir = Join-Path $root "Licenses/Qt/$module"
    $records = @(Get-ChildItem -LiteralPath $dir -Filter qt_attribution.json -File -Recurse)
    if (!$records.Count -or !(Test-Path "$dir/LICENSES/LGPL-3.0-only.txt")) { throw "Missing $module notices" }
    foreach ($record in $records) {
        foreach ($entry in ([IO.File]::ReadAllText($record.FullName) | ConvertFrom-Json)) {
            if ($entry.LicenseFile -and !(Test-Path -LiteralPath (Join-Path $record.DirectoryName $entry.LicenseFile))) {
                throw "Missing Qt attribution file for $($entry.Id)"
            }
        }
    }
    $inventory = [IO.File]::ReadAllText("$root/Licenses/$module-6.8.3.spdx")
    foreach ($block in ($inventory -split '(?m)^FileName: ')) {
        if ($block -match '^.*/([^/\r\n]+\.dll)\r?\n') {
            $name = $Matches[1]
            if ($block -match '(?m)^LicenseConcluded: .*\bLGPL-3\.0-only\b') { $allowed[$name] = $true }
        }
    }
}
foreach ($file in Get-ChildItem -LiteralPath $root -Recurse -File) {
    $rel = $file.FullName.Substring($root.Length + 1).Replace('\','/')
    if ($file.Name -match '^(msvcp|vcruntime|concrt|vcomp|vccorlib|mfc|ucrtbase|api-ms-win-crt).*\.dll$') {
        throw "Microsoft runtime in portable package: $rel"
    }
    if ($rel -in 'ROMGarden.exe','ROMGarden.Player.exe','SDL3.dll','Cores/mgba_libretro.dll','Cores/melondsds_libretro.dll') { continue }
    if ($file.Extension -in '.exe','.msi','.com','.sys','.gb','.gbc','.gba','.nds','.sav','.state','.backup') {
        throw "Unexpected packaged file: $rel"
    }
    if ($file.Extension -ne '.dll') { continue }
    if (!$allowed[$file.Name]) { throw "Review unrecognized DLL or Qt license: $rel" }
    if ($QtSdk) {
        $hash = (Get-FileHash -LiteralPath $file.FullName).Hash
        $match = Get-ChildItem -LiteralPath $QtSdk -Recurse -File -Filter $file.Name |
            Where-Object { (Get-FileHash -LiteralPath $_.FullName).Hash -eq $hash }
        if (!$match) { throw "DLL differs from the pinned Qt SDK: $rel" }
    }
}
Write-Host 'Verified runtime inventory, Qt sources, third-party notices and mGBA build inputs.'
