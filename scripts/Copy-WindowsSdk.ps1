# Copies what a build on Linux needs from a mounted Windows system drive into $Destination: the
# MSVC toolset the pinned Clang accepts, the newest Windows SDK's headers and x64 libraries, and
# the Visual C++ runtime scripts/package.ps1 ships. Never writes to the Windows drive.
. "$PSScriptRoot/Select-Msvc.ps1"

function Copy-WindowsSdk([string]$WindowsDrive, [string]$Destination, [int]$ClangMajor) {
    $visualStudio = "$WindowsDrive/Program Files (x86)/Microsoft Visual Studio/18/BuildTools"
    $kits = "$WindowsDrive/Program Files (x86)/Windows Kits/10"
    foreach ($path in @("$visualStudio/VC/Tools/MSVC", "$kits/Include")) {
        if (!(Test-Path -LiteralPath $path)) { throw "Not found on the Windows drive: $path" }
    }
    $msvc = (Select-MsvcFor $visualStudio $ClangMajor).FullName
    $version = Get-ChildItem "$kits/Include" -Directory | Sort-Object { [version]$_.Name } -Descending | Select-Object -First 1
    $runtime = Get-ChildItem -Path "$visualStudio/VC/Redist/MSVC/*/x64/Microsoft.VC*.CRT" -Directory |
        Sort-Object { [version]$_.Parent.Parent.Name } | Select-Object -Last 1
    if (!$runtime) { throw "No Visual C++ redistributable under $visualStudio/VC/Redist/MSVC" }
    $folders = [ordered]@{
        "$msvc/include"                               = 'msvc/include'
        "$msvc/lib/x64"                               = 'msvc/lib/x64'
        "$($version.FullName)"                        = "kits/Include/$($version.Name)"
        "$kits/Lib/$($version.Name)/ucrt/x64"         = "kits/Lib/$($version.Name)/ucrt/x64"
        "$kits/Lib/$($version.Name)/um/x64"           = "kits/Lib/$($version.Name)/um/x64"
        "$($runtime.FullName)"                        = 'runtime'
    }
    # Copied beside the destination and moved in when complete, so a stopped copy is not used.
    $partial = "$Destination.partial"
    if (Test-Path -LiteralPath $partial) { Remove-Item -LiteralPath $partial -Recurse -Force }
    foreach ($folder in $folders.GetEnumerator()) {
        $target = "$partial/$($folder.Value)"
        New-Item -ItemType Directory -Force (Split-Path $target -Parent) | Out-Null
        Copy-Item -LiteralPath $folder.Key $target -Recurse
    }
    if (Test-Path -LiteralPath $Destination) { Remove-Item -LiteralPath $Destination -Recurse -Force }
    Move-Item -LiteralPath $partial $Destination
    Write-Output "Copied MSVC $(Split-Path $msvc -Leaf) and Windows SDK $($version.Name)"
}
