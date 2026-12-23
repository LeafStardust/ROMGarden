param([Parameter(Mandatory)][string]$Package, [switch]$Desktop, [scriptblock]$BeforePlayer)
$ErrorActionPreference = 'Stop'
$dir = Join-Path ([IO.Path]::GetTempPath()) ("ROMGarden " + [guid]::NewGuid())
New-Item -ItemType Directory -Path $dir | Out-Null
if (!$Desktop) {
    $env:SDL_VIDEODRIVER = 'dummy'
    $env:SDL_AUDIODRIVER = 'dummy'
    $env:SDL_RENDER_DRIVER = 'software'
}
$exe = Join-Path $dir 'ROMGarden.Player.exe'
function Invoke-PlayerTest($rom, $pattern, $success = $true, $number = 0) {
    $ErrorActionPreference = 'Continue'
    $params = @()
    if ($number) { $params = @('--profile', $number) }
    # Preserve native stderr lines even in narrow PowerShell job hosts.
    $output = (& $exe $rom @params --smoke 2>&1 | ForEach-Object { $_.ToString() }) -join "`n"
    if (($LASTEXITCODE -eq 0) -ne $success -or $output -notmatch $pattern) {
        throw "Unexpected Player result ($LASTEXITCODE) $output"
    }
    if ($success) { Write-Host $output } else { Write-Host "Expected failure matched $pattern" }
}
try {
    Copy-Item "$Package/ROMGarden.Player.exe","$Package/SDL3.dll" -Destination $dir
    if ($BeforePlayer) { & $BeforePlayer $exe }
    $gb = Join-Path $dir 'counter.gb'
    $bytes = New-Object byte[] 32768
    # Jump to $0150. Four detection bytes and an MBC1 cartridge with 8 KiB battery RAM.
    ([byte[]](0xc3,0x50,1,0,0xce,0xed,0x66,0x66)).CopyTo($bytes,256)
    $bytes[0x147] = 3
    $bytes[0x149] = 2
    # Enable RAM, increment [$A000] once, then loop.
    ([byte[]](0x3e,10,0xea,0,0,0x21,0,0xa0,0x34,0x18,0xfe)).CopyTo($bytes,336)
    [IO.File]::WriteAllBytes($gb,$bytes)
    Invoke-PlayerTest $gb 'Cannot load Cores' $false
    Copy-Item "$Package/Cores" -Destination $dir -Recurse
    Invoke-PlayerTest $gb '160x144 audio OK'
    $save = (Get-ChildItem "$dir/Data" -Recurse -Filter game.sav).FullName
    $first = [IO.File]::ReadAllBytes($save)
    if ($first.Length -ne 8192) { throw 'Unexpected SRAM size' }
    # Simulate the original profile layout inside this generated test directory.
    $profileDir = Split-Path (Split-Path $save)
    Remove-Item -LiteralPath (Join-Path $profileDir 'profile.json')
    $lock = [IO.File]::Open((Join-Path (Split-Path $save) 'profile.lock'),'OpenOrCreate','Write','None')
    try { Invoke-PlayerTest $gb 'already open' $false } finally { $lock.Dispose() }
    Invoke-PlayerTest $gb '160x144 audio OK'
    if ([IO.File]::ReadAllBytes($save)[0] -ne (($first[0]+1) % 256)) { throw 'SRAM was not restored' }
    if (@(Get-ChildItem "$profileDir/Backups" -Filter '*.backup').Count -ne 1) { throw 'Legacy backup missing' }
    Invoke-PlayerTest $gb '160x144 audio OK' $true 2
    $second = (Get-ChildItem "$dir/Data" -Recurse -Filter game.sav | Where-Object FullName -ne $save).FullName
    if ([IO.File]::ReadAllBytes($second)[0] -ne $first[0]) { throw 'Profiles shared RAM' }
    Invoke-PlayerTest $gb '160x144 audio OK'
    if ([IO.File]::ReadAllBytes($second)[0] -ne (($first[0]+1) % 256)) { throw 'Wrong active profile' }
    if ([IO.File]::ReadAllBytes($save)[0] -ne (($first[0]+1) % 256)) { throw 'Default save modified' }
    Invoke-PlayerTest $gb '160x144 audio OK' $true 1
    [IO.File]::WriteAllBytes($save,[byte[]](42))
    Invoke-PlayerTest $gb 'Incompatible save' $false
    if ([IO.File]::ReadAllBytes($save).Length -ne 1) { throw 'Corrupt save overwritten' }

    $bytes[0x143] = 0xc0
    [IO.File]::WriteAllBytes("$gb.gbc",$bytes)
    Invoke-PlayerTest "$gb.gbc" '160x144 audio OK'
    $colorSaves = @(Get-ChildItem "$dir/Data" -Recurse -Filter game.sav |
        Where-Object { $_.FullName -notin @($save, $second) })
    if ($colorSaves.Count -ne 1 -or $colorSaves[0].Length -ne 8192) { throw 'Expected separate 8 KiB GBC save' }
    $colorPath = $colorSaves[0].FullName
    $before = [IO.File]::ReadAllBytes($colorPath)[0]
    Invoke-PlayerTest "$gb.gbc" '160x144 audio OK'
    if ([IO.File]::ReadAllBytes($colorPath)[0] -ne (($before+1) % 256)) { throw 'GBC restore failed' }
    $arm = New-Object byte[] 32768
    [IO.File]::WriteAllBytes("$gb.gba",$arm)
    Invoke-PlayerTest "$gb.gba" 'could not load' $false
    # ARM branch to $C0. Increment the first SRAM byte at $0E000000 and loop.
    ([byte[]](0x2e,0,0,0xea)).CopyTo($arm,0)
    ([byte[]](0x0e,0x04,0xa0,0xe3, 0,0x10,0xd0,0xe5, 1,0x10,0x81,0xe2,
              0,0x10,0xc0,0xe5, 0xfe,0xff,0xff,0xea)).CopyTo($arm,192)
    $arm[0xb2] = 0x96
    [IO.File]::WriteAllBytes("$gb.gba",$arm)
    Invoke-PlayerTest "$gb.gba" '240x160 audio OK'
    $gbaSave = @(Get-ChildItem "$dir/Data" -Recurse -Filter game.sav | Where-Object Length -eq 32768)
    if ($gbaSave.Count -ne 1) { throw 'Expected one 32 KiB GBA save' }
    $before = [IO.File]::ReadAllBytes($gbaSave[0].FullName)[0]
    Invoke-PlayerTest "$gb.gba" '240x160 audio OK'
    if ([IO.File]::ReadAllBytes($gbaSave[0].FullName)[0] -ne (($before+1) % 256)) { throw 'GBA restore failed' }

    # Two ARM self-loops and a minimal original DS header.
    $ds = Join-Path $dir 'dual screen.NDS'
    $image = New-Object byte[] 131072
    [Text.Encoding]::ASCII.GetBytes('ROMGARDEN   RGM1').CopyTo($image,0)
    [IO.File]::WriteAllBytes($ds,$image)
    Invoke-PlayerTest $ds 'Invalid or truncated Nintendo DS' $false
    foreach ($offset in 0x200,0x8000) {
        $header = if ($offset -eq 0x200) { 0x20 } else { 0x30 }
        $address = if ($header -eq 0x20) { 0x02000000 } else { 0x03800000 }
        foreach ($value in $offset,$address,$address,4) {
            [BitConverter]::GetBytes([int]$value).CopyTo($image,$header)
            $header += 4
        }
        ([byte[]](0xfe,0xff,0xff,0xea)).CopyTo($image,$offset)
    }
    [IO.File]::WriteAllBytes($ds,$image)
    $dsCore = Join-Path $dir 'Cores/melondsds_libretro.dll'
    Move-Item -LiteralPath $dsCore -Destination "$dsCore.disabled"
    Invoke-PlayerTest $ds 'Cannot load Cores/melondsds_libretro.dll' $false
    Move-Item -LiteralPath "$dsCore.disabled" -Destination $dsCore
    Invoke-PlayerTest $ds '256x384 audio OK'
} finally {
    if ((Split-Path $dir -Parent) -eq [IO.Path]::GetTempPath().TrimEnd('\') -and
        (Split-Path $dir -Leaf) -match '^ROMGarden [0-9a-f-]{36}$') {
        Remove-Item -LiteralPath $dir -Force -Recurse
    }
}
