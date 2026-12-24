param([Parameter(Mandatory)][string]$Package, [scriptblock]$BeforePlayer)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path -LiteralPath $Package).Path
foreach ($folder in 'Data','Library','Config','Removed') {
    if (Test-Path -LiteralPath (Join-Path $root $folder)) {
        throw 'Use a fresh install directory without user data.'
    }
}
if (Get-ChildItem -LiteralPath $root -File -Recurse |
    Where-Object { $_.Extension -in '.gb','.gbc','.gba','.nds','.sav','.state','.backup' }) {
    throw 'Package contains game or progress files.'
}

# Keep SDK paths and local Qt installations out of DLL and plugin discovery.
$vars = 'Path','QT_PLUGIN_PATH','QT_QPA_PLATFORM_PLUGIN_PATH','QML_IMPORT_PATH','QML2_IMPORT_PATH',
    'QT_QPA_PLATFORM','QT_QUICK_BACKEND','SDL_VIDEODRIVER','SDL_AUDIODRIVER','SDL_RENDER_DRIVER'
$saved = @{}
foreach ($name in $vars) { $saved[$name] = [Environment]::GetEnvironmentVariable($name) }
try {
    foreach ($name in $vars) { [Environment]::SetEnvironmentVariable($name,$null) }
    $env:Path = "$env:SystemRoot\System32;$env:SystemRoot"
    $env:QT_QPA_PLATFORM = 'offscreen'
    $env:QT_QUICK_BACKEND = 'software'
    $env:SDL_VIDEODRIVER = 'dummy'
    $env:SDL_AUDIODRIVER = 'dummy'
    $env:SDL_RENDER_DRIVER = 'software'
    & "$PSScriptRoot\smoke.ps1" $root -BeforePlayer $BeforePlayer
    & "$root\ROMGarden.exe" --smoke | Out-Host
    if ($LASTEXITCODE) { throw "Packaged launcher failed ($LASTEXITCODE)" }
} finally {
    foreach ($name in $vars) { [Environment]::SetEnvironmentVariable($name,$saved[$name]) }
}
