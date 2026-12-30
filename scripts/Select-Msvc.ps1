# The newest installed MSVC toolset whose standard library accepts the pinned clang. Each
# toolset's yvals_core.h names the oldest clang it supports and refuses to compile with less
# (14.52 wants Clang 22), so the newest toolset is not always usable.
function Select-Msvc([string]$VisualStudioRoot, [string]$LlvmBin) {
    $clang = "$LlvmBin/clang++.exe"
    if (!(Test-Path -LiteralPath $clang)) { throw "Missing build prerequisite: $clang (run scripts/bootstrap.ps1)" }
    if ((& $clang --version | Out-String) -notmatch 'clang version (\d+)') { throw "Could not read the version of $clang" }
    Select-MsvcFor $VisualStudioRoot ([int]$Matches[1])
}

function Select-MsvcFor([string]$VisualStudioRoot, [int]$ClangMajor) {
    $toolsets = Get-ChildItem "$VisualStudioRoot/VC/Tools/MSVC" -Directory | Sort-Object { [version]$_.Name } -Descending
    foreach ($toolset in $toolsets) {
        $header = "$($toolset.FullName)/include/yvals_core.h"
        if (!(Test-Path -LiteralPath $header)) { continue }
        $needs = Select-String -LiteralPath $header -Pattern 'expected Clang (\d+)' | Select-Object -First 1
        if (!$needs -or [int]$needs.Matches[0].Groups[1].Value -le $clangMajor) { return $toolset }
    }
    throw "No MSVC toolset in $VisualStudioRoot works with Clang $clangMajor. Installed: $($toolsets.Name -join ', ')"
}
