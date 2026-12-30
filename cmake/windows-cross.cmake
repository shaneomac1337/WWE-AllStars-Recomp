# Builds the Windows x64 port on Linux: the pinned Clang and lld with the Windows SDK and MSVC
# files scripts/bootstrap.ps1 copies into .tools/windows-sdk. Used by scripts/build.ps1 through
# scripts/Use-CrossToolchain.ps1, which writes overlay.yaml: the SDK's headers and libraries name
# each other in any letter case, so Clang and lld read them through a case-insensitive overlay.

set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_VERSION 10.0)
set(CMAKE_SYSTEM_PROCESSOR AMD64)

get_filename_component(_wwe_tools "${CMAKE_CURRENT_LIST_DIR}/../.tools" ABSOLUTE)
set(_wwe_llvm "${_wwe_tools}/llvm-21.1.8-linux/bin")
set(_wwe_sdk "${_wwe_tools}/windows-sdk")
set(_wwe_msvc "${_wwe_sdk}/msvc")
set(_wwe_kits "${_wwe_sdk}/kits")
file(GLOB _wwe_version LIST_DIRECTORIES true RELATIVE "${_wwe_kits}/Include" "${_wwe_kits}/Include/10.*")
list(LENGTH _wwe_version _wwe_count)
if(NOT _wwe_count EQUAL 1)
    message(FATAL_ERROR "Expected one Windows SDK version in ${_wwe_kits}/Include (run scripts/bootstrap.ps1)")
endif()

set(CMAKE_C_COMPILER "${_wwe_llvm}/clang")
set(CMAKE_CXX_COMPILER "${_wwe_llvm}/clang++")
set(CMAKE_LINKER "${_wwe_llvm}/lld-link")
set(CMAKE_AR "${_wwe_llvm}/llvm-ar")
set(CMAKE_RANLIB "${_wwe_llvm}/llvm-ranlib")
set(CMAKE_MT "${_wwe_llvm}/llvm-mt")
set(CMAKE_RC_COMPILER "${_wwe_llvm}/llvm-rc")
set(CMAKE_C_COMPILER_TARGET x86_64-pc-windows-msvc)
set(CMAKE_CXX_COMPILER_TARGET x86_64-pc-windows-msvc)
set(CMAKE_ASM_COMPILER_TARGET x86_64-pc-windows-msvc)

# The compiler version Clang reads from cl.exe on Windows. The copied toolset's own headers name
# the one they need.
file(STRINGS "${_wwe_msvc}/include/yvals_core.h" _wwe_cl REGEX "expected MSVC" LIMIT_COUNT 1)
if(NOT _wwe_cl MATCHES "expected MSVC (Compiler )?([0-9]+\\.[0-9]+)")
    message(FATAL_ERROR "No compiler version in ${_wwe_msvc}/include/yvals_core.h")
endif()
set(_wwe_cl "${CMAKE_MATCH_2}")
set(_wwe_compile "-march=x86-64-v2 -fms-compatibility-version=${_wwe_cl} -Xclang -ivfsoverlay -Xclang \"${_wwe_sdk}/overlay.yaml\"")
set(CMAKE_RC_FLAGS_INIT "-I \"${_wwe_sdk}/rc-include\"")
foreach(_wwe_dir "${_wwe_msvc}/include" "${_wwe_kits}/Include/${_wwe_version}/ucrt"
        "${_wwe_kits}/Include/${_wwe_version}/shared" "${_wwe_kits}/Include/${_wwe_version}/um"
        "${_wwe_kits}/Include/${_wwe_version}/winrt")
    string(APPEND _wwe_compile " -Xclang -internal-isystem -Xclang \"${_wwe_dir}\"")
    string(APPEND CMAKE_RC_FLAGS_INIT " -I \"${_wwe_dir}\"")
endforeach()
set(CMAKE_C_FLAGS_INIT "${_wwe_compile}")
set(CMAKE_CXX_FLAGS_INIT "${_wwe_compile}")

set(_wwe_link "-Xlinker /vfsoverlay:\"${_wwe_sdk}/overlay.yaml\"")
foreach(_wwe_dir "${_wwe_msvc}/lib/x64" "${_wwe_kits}/Lib/${_wwe_version}/ucrt/x64"
        "${_wwe_kits}/Lib/${_wwe_version}/um/x64")
    string(APPEND _wwe_link " -Xlinker /libpath:\"${_wwe_dir}\"")
endforeach()
foreach(_wwe_kind EXE SHARED MODULE)
    set(CMAKE_${_wwe_kind}_LINKER_FLAGS_INIT "${_wwe_link}")
endforeach()

# Programs come from this PC, headers and libraries never do.
set(CMAKE_FIND_ROOT_PATH "${_wwe_msvc}" "${_wwe_kits}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
