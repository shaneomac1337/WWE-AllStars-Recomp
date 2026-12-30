# On Linux, the CMake arguments that build the Windows port (cmake/windows-cross.cmake). Writes
# the SDK's case-insensitive overlay first when it is missing or the project folder has moved.
function Use-CrossToolchain([string]$ProjectRoot) {
    $sdk = "$ProjectRoot/.tools/windows-sdk"
    foreach ($path in @("$ProjectRoot/.tools/llvm-21.1.8-linux/bin/clang++", "$sdk/msvc/include/vector", "$sdk/kits/Include")) {
        if (!(Test-Path -LiteralPath $path)) { throw "Missing build prerequisite: $path (run scripts/bootstrap.ps1)" }
    }
    # llvm-rc cannot read the overlay; this is the one name winver.h spells in another case.
    $rcInclude = "$sdk/rc-include"
    if (!(Test-Path -LiteralPath "$rcInclude/SpecStrings.h")) {
        New-Item -ItemType Directory -Force $rcInclude | Out-Null
        $shared = (Get-Item "$sdk/kits/Include/10.*/shared/specstrings.h").FullName
        New-Item -ItemType SymbolicLink -Force -Path "$rcInclude/SpecStrings.h" -Target ([IO.Path]::GetRelativePath($rcInclude, $shared)) | Out-Null
    }
    $overlay = "$sdk/overlay.yaml"
    # The overlay holds full paths.
    if (!(Test-Path -LiteralPath $overlay) -or !(Get-Content -LiteralPath $overlay -Raw).Contains("`"$sdk/msvc/include`"")) {
        # The format Clang and lld read (LLVM's WinMsvc.cmake writes the same): each directory
        # with its own files. JSON is YAML.
        $roots = foreach ($directory in Get-ChildItem "$sdk/msvc", "$sdk/kits" -Directory -Recurse) {
            $files = @([IO.Directory]::GetFiles($directory.FullName))
            if ($files) {
                @{ name = $directory.FullName; type = 'directory'; contents = @($files | ForEach-Object {
                    @{ name = [IO.Path]::GetFileName($_); type = 'file'; 'external-contents' = $_ } }) }
            }
        }
        @{ version = 0; 'case-sensitive' = $false; roots = @($roots) } |
            ConvertTo-Json -Depth 6 -Compress | Set-Content -LiteralPath "$overlay.$PID"
        # Moved in whole: two build.ps1 runs at once must not write into the same file.
        Move-Item -LiteralPath "$overlay.$PID" $overlay -Force
    }
    @('-G', 'Ninja', "-DCMAKE_TOOLCHAIN_FILE=$ProjectRoot/cmake/windows-cross.cmake")
}
