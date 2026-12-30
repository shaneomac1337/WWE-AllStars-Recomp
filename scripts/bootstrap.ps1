# On Linux this sets up a build of the Windows program (cmake/windows-cross.cmake). It copies the
# Windows SDK and MSVC files, which Microsoft does not offer for Linux, from a Windows system drive
# mounted at -WindowsDrive (read-only is enough).
param([string]$SevenZipPath, [string]$WindowsDrive)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/Invoke-Hidden.ps1"
$projectRoot = Split-Path $PSScriptRoot -Parent
Set-Location $projectRoot
New-Item -ItemType Directory -Force .tools | Out-Null
$artifacts = @(
    @{
        File = 'rexglue-sdk-0.10.0-win-amd64.zip'
        Url = 'https://github.com/rexglue/rexglue-sdk/releases/download/v0.10.0/rexglue-sdk-0.10.0-win-amd64.zip'
        Sha256 = 'ad4485da853fbe932e9f5dbb643f9b5fe85dc73775ebbad4df6879fe6df0c11b'
        Destination = '.tools/rexglue-0.10.0'
        Executable = '.tools/rexglue-0.10.0/win-amd64/bin/rexglue.exe'
    },
    @{
        File = 'LLVM-21.1.8-win64.exe'
        Url = 'https://github.com/llvm/llvm-project/releases/download/llvmorg-21.1.8/LLVM-21.1.8-win64.exe'
        Sha256 = '7a5386c26497db1691f320121e5b113364dd0274b98e55f15f4dbc00c0450113'
        Destination = '.tools/llvm-21.1.8'
        Executable = '.tools/llvm-21.1.8/bin/clang++.exe'
    },
    @{
        # The launcher's SDK, pinned by launcher/global.json. Microsoft publishes SHA-512 only
        # (https://builds.dotnet.microsoft.com/dotnet/release-metadata/10.0/releases.json).
        File = 'dotnet-sdk-10.0.405-win-x64.zip'
        Url = 'https://builds.dotnet.microsoft.com/dotnet/Sdk/10.0.405/dotnet-sdk-10.0.405-win-x64.zip'
        Sha512 = '0f6f74b00a3a610520f722ae54ef00fdd5039df797eae23f42ed705a0d7d156759ca4aedbf888f5039d60d75e9a547e330e03e3f73a567a06c519fb09237c282'
        Destination = '.tools/dotnet-sdk'
        # The version's own folder: a new pin installs beside the SDK already there.
        Executable = '.tools/dotnet-sdk/sdk/10.0.405/dotnet.dll'
    },
    @{
        # The game server's Go (server/go.mod names the same version). The zip holds a go/ folder.
        File = 'go1.27.1.windows-amd64.zip'
        Url = 'https://go.dev/dl/go1.27.1.windows-amd64.zip'
        Sha256 = 'a3911b5e0e1b1053f25ed0675f4c1c6aad1e2bfcf253df2b9be4caabd2edd95d'
        Destination = '.tools'
        Executable = '.tools/go/bin/go.exe'
    },
    @{
        # The SDK's online client (patches/rexglue-online.patch): libcurl and rapidjson at the
        # commits the Xenia netplay fork pins (6dbaa1f). The zips hold a <name>-<commit>/ folder.
        File = 'curl-a05f349.zip'
        Url = 'https://github.com/curl/curl/archive/a05f34973e6c4bb629d018f7cb51487be1c904d8.zip'
        Sha256 = '7e43e784d0a66573d82405cd85e594afed845955cfb0c4838f0fc5ff3c3d26a4'
        Destination = '.tools'
        Executable = '.tools/curl-a05f34973e6c4bb629d018f7cb51487be1c904d8/CMakeLists.txt'
    },
    @{
        File = 'rapidjson-7c73dd7.zip'
        Url = 'https://github.com/Tencent/rapidjson/archive/7c73dd7de7c4f14379b781418c6e947ad464c818.zip'
        Sha256 = '9aa224aea970ac2cd8edf21d8215c70ef66f2e4ad29ae127c1e0c72729c1733f'
        Destination = '.tools'
        Executable = '.tools/rapidjson-7c73dd7de7c4f14379b781418c6e947ad464c818/include/rapidjson/rapidjson.h'
    },
    @{
        # UPnP port mapping for online play (--wwe_online_upnp): miniupnpc 2.3.3 at the
        # commit the Xenia netplay fork pins (6dbaa1f, third_party/miniupnp).
        File = 'miniupnp-b5e5d2e.zip'
        Url = 'https://github.com/miniupnp/miniupnp/archive/b5e5d2eb069822b7f00d56c8e61033b9d500e60c.zip'
        Sha256 = 'fce90c333069569cfe46feb69bc2e03c91033693202cbcd6dc9197786770f9ee'
        Destination = '.tools'
        Executable = '.tools/miniupnp-b5e5d2eb069822b7f00d56c8e61033b9d500e60c/miniupnpc/CMakeLists.txt'
    }
)
if ($IsLinux) {
    # The sources are the same on both; the programs are not.
    $artifacts = @($artifacts | Where-Object { $_.File -match '^(curl|rapidjson|miniupnp)-' }) + @(
        @{
            File = 'rexglue-sdk-0.10.0-linux-amd64.zip'
            Url = 'https://github.com/rexglue/rexglue-sdk/releases/download/v0.10.0/rexglue-sdk-0.10.0-linux-amd64.zip'
            Sha256 = '0388edb3f8fb1444f1b0ad5d440cb02d9690ac20a76b04fd6b7dcc19f59328a6'
            Destination = '.tools/rexglue-0.10.0'
            Executable = '.tools/rexglue-0.10.0/linux-amd64/bin/rexglue'
        },
        @{
            File = 'LLVM-21.1.8-Linux-X64.tar.xz'
            Url = 'https://github.com/llvm/llvm-project/releases/download/llvmorg-21.1.8/LLVM-21.1.8-Linux-X64.tar.xz'
            Sha256 = 'b3b7f2801d15d50736acea3c73982994d025b01c2f035b91ae3b49d1b575732b'
            Destination = '.tools/llvm-21.1.8-linux'
            Executable = '.tools/llvm-21.1.8-linux/bin/clang++'
            # The whole archive unpacks to many times this.
            Members = @('clang', 'clang++', 'clang-21', 'clang-cl', 'clang-scan-deps', 'lld', 'lld-link', 'llvm-ar', 'llvm-lib',
                'llvm-mt', 'llvm-nm', 'llvm-objdump', 'llvm-pdbutil', 'llvm-ranlib', 'llvm-rc', 'llvm-readobj',
                'llvm-symbolizer' | ForEach-Object { "LLVM-21.1.8-Linux-X64/bin/$_" }) + 'LLVM-21.1.8-Linux-X64/lib/clang'
            Strip = 1
        },
        @{
            File = 'dotnet-sdk-10.0.405-linux-x64.tar.gz'
            Url = 'https://builds.dotnet.microsoft.com/dotnet/Sdk/10.0.405/dotnet-sdk-10.0.405-linux-x64.tar.gz'
            Sha512 = '04194d97c08e371b9a91fa0617ad23dc6b228d3f7c776201c01af1433d569f95f3f30c88c6617c3bbc70f54eb8b4c4333a8b02bdb3ec80fb684dce54e2a37da5'
            Destination = '.tools/dotnet-sdk'
            Executable = '.tools/dotnet-sdk/sdk/10.0.405/dotnet.dll'
        },
        @{
            File = 'go1.27.1.linux-amd64.tar.gz'
            Url = 'https://go.dev/dl/go1.27.1.linux-amd64.tar.gz'
            Sha256 = '63d339f0da5ab53635a56f2490a7984dfe12dfcff22ad749f63edaf590168445'
            Destination = '.tools/go'
            Executable = '.tools/go/bin/go'
            Strip = 1
        }
    )
}
foreach ($artifact in $artifacts) {
    if (Test-Path -LiteralPath $artifact.Executable) {
        Write-Output "Present $($artifact.Executable)"
        continue
    }
    $archive = Join-Path '.tools' $artifact.File
    if (!(Test-Path -LiteralPath $archive)) {
        Invoke-WebRequest $artifact.Url -OutFile $archive
    }
    $algorithm = if ($artifact.Sha512) { 'SHA512' } else { 'SHA256' }
    $expected = if ($artifact.Sha512) { $artifact.Sha512 } else { $artifact.Sha256 }
    if ((Get-FileHash $archive -Algorithm $algorithm).Hash -ne $expected) {
        throw "Checksum mismatch: $archive. No files were extracted."
    }
    if ($archive.EndsWith('.zip')) {
        Expand-Archive $archive $artifact.Destination -Force
    } elseif ($archive -match '\.tar\.[gx]z$') {
        # Unpacked beside the destination, over links to what is there already, and moved in when
        # complete, so a stopped run does not leave half a tool that looks present.
        $partial = "$($artifact.Destination).partial"
        if (Test-Path -LiteralPath $partial) { Remove-Item -LiteralPath $partial -Recurse -Force }
        New-Item -ItemType Directory $partial | Out-Null
        if (Test-Path -LiteralPath $artifact.Destination) {
            $null = Invoke-Hidden (Get-Command cp).Source @('-al', "$($artifact.Destination)/.", "$partial/")
        }
        $null = Invoke-Hidden (Get-Command tar).Source (@('-xf', $archive, '-C', $partial,
            "--strip-components=$([int]$artifact.Strip)") + @($artifact.Members | Where-Object { $_ }))
        if (Test-Path -LiteralPath $artifact.Destination) { Remove-Item -LiteralPath $artifact.Destination -Recurse -Force }
        Move-Item -LiteralPath $partial $artifact.Destination
    } else {
        if (!$SevenZipPath) {
            $SevenZipPath = @((Get-Command 7z -ErrorAction SilentlyContinue).Source,
                "$env:ProgramFiles/7-Zip/7z.exe", "${env:ProgramFiles(x86)}/7-Zip/7z.exe") |
                Where-Object { $_ -and (Test-Path -LiteralPath $_) } | Select-Object -First 1
        }
        if (!$SevenZipPath -or !(Test-Path -LiteralPath $SevenZipPath)) {
            throw '7-Zip not found. Install it from https://www.7-zip.org or pass -SevenZipPath with the path to 7z.exe.'
        }
        Invoke-Hidden $SevenZipPath @('x', $archive, "-o$($artifact.Destination)", '-y')
    }
    Write-Output "Verified $($artifact.File)"
}
if ($IsLinux) {
    # Expand-Archive drops the executable bit.
    $null = Invoke-Hidden (Get-Command chmod).Source @('+x', '.tools/rexglue-0.10.0/linux-amd64/bin/rexglue')
    if ((& (Get-Command ldd).Source '.tools/llvm-21.1.8-linux/bin/lld' | Out-String) -match '(\S+) => not found') {
        throw "The pinned LLVM's linker needs $($Matches[1]). Install it, or copy it into .tools/llvm-21.1.8-linux/lib (Arch: package libxml2-legacy)."
    }
    if (Test-Path -LiteralPath '.tools/windows-sdk/msvc/include/vector') {
        Write-Output 'Present .tools/windows-sdk'
    } else {
        if (!$WindowsDrive) {
            throw 'The build needs the Windows SDK and MSVC files. Mount a Windows drive that has Visual Studio 2026 Build Tools and pass it as -WindowsDrive.'
        }
        . "$PSScriptRoot/Copy-WindowsSdk.ps1"
        Copy-WindowsSdk $WindowsDrive "$projectRoot/.tools/windows-sdk" 21
    }
}
Write-Output 'Local toolchain is ready. No system installation or PATH changes were made.'
