# Runs a Windows program of this project on Linux: umu-run with the GE-Proton and Steam runtime
# kept in .tools and a prefix in out/. Sets $LASTEXITCODE.
function Invoke-Proton([string]$ProjectRoot, [string]$Program, [string[]]$Arguments = @()) {
    $proton = Get-ChildItem "$ProjectRoot/.tools/proton" -Directory -Filter 'GE-Proton*' -ErrorAction SilentlyContinue |
        Select-Object -Last 1
    if (!$proton) { throw 'No GE-Proton in .tools/proton: unpack a release from https://github.com/GloriousEggroll/proton-ge-custom/releases there.' }
    $umu = (Get-Command umu-run -ErrorAction Stop).Source
    $env:PROTONPATH = $proton.FullName
    $env:UMU_FOLDERS_PATH = "$ProjectRoot/.tools/umu"
    $env:WINEPREFIX = "$ProjectRoot/out/proton-prefix"
    $env:GAMEID = 'umu-default'
    New-Item -ItemType Directory -Force $env:WINEPREFIX | Out-Null
    Push-Location (Split-Path $Program -Parent)
    try { & $umu $Program @Arguments } finally { Pop-Location }
}
