# ============================================================================
# CreateAppImage.cmake
# Creates AppImage packages for Linux distribution
# ============================================================================
#
# TODO: Implement go-appimage, update information with GitHub Releases, signing
#

message(STATUS "QGC: Creating AppImage...")

# During install(SCRIPT), CMAKE_BINARY_DIR may not refer to the original build
# tree. QGC_BUILD_DIR is passed explicitly from Install.cmake to ensure we
# always reference the correct build directory.
if(DEFINED QGC_BUILD_DIR AND NOT QGC_BUILD_DIR STREQUAL "")
    set(QGC_APPIMAGE_BUILD_DIR "${QGC_BUILD_DIR}")
elseif(DEFINED CMAKE_BINARY_DIR AND NOT CMAKE_BINARY_DIR STREQUAL "")
    set(QGC_APPIMAGE_BUILD_DIR "${CMAKE_BINARY_DIR}")
else()
    message(FATAL_ERROR
        "QGC: Cannot determine build directory for AppImage creation. "
        "Neither QGC_BUILD_DIR nor CMAKE_BINARY_DIR is set."
    )
endif()

# Detect AppDir layout: plain install prefix, usr-prefixed, or legacy AppDir
if(EXISTS "${CMAKE_INSTALL_PREFIX}/usr/bin/${CMAKE_PROJECT_NAME}")
    set(APPDIR_PATH "${CMAKE_INSTALL_PREFIX}")
    set(APPDIR_USR_PATH "${CMAKE_INSTALL_PREFIX}/usr")
elseif(EXISTS "${QGC_APPIMAGE_BUILD_DIR}/AppDir/usr/bin/${CMAKE_PROJECT_NAME}")
    set(APPDIR_PATH "${QGC_APPIMAGE_BUILD_DIR}/AppDir")
    set(APPDIR_USR_PATH "${APPDIR_PATH}/usr")
else()
    message(FATAL_ERROR
        "QGC: Could not locate staged AppDir for ${CMAKE_PROJECT_NAME}. "
        "Checked ${CMAKE_INSTALL_PREFIX}/usr/bin "
        "and ${QGC_APPIMAGE_BUILD_DIR}/AppDir/usr/bin."
    )
endif()

set(APPIMAGE_PATH "${QGC_APPIMAGE_BUILD_DIR}/${CMAKE_PROJECT_NAME}-${CMAKE_SYSTEM_PROCESSOR}.AppImage")

# ============================================================================
# Helper Functions
# ============================================================================

include("${CMAKE_CURRENT_LIST_DIR}/../modules/Download.cmake")

# Usage: download_tool(VAR URL [EXPECTED_HASH hash])
function(download_tool VAR URL)
    cmake_parse_arguments(_DT "" "EXPECTED_HASH" "" ${ARGN})
    cmake_path(GET URL FILENAME _name)
    set(_args
        FILENAME "${_name}"
        DESTINATION_DIR "${QGC_APPIMAGE_BUILD_DIR}/tools"
        RESULT_VAR _dest
        URLS "${URL}"
        TIMEOUT 300
        INACTIVITY_TIMEOUT 30
        LOG_TAG "QGC"
    )
    if(_DT_EXPECTED_HASH)
        list(APPEND _args EXPECTED_HASH "${_DT_EXPECTED_HASH}")
    endif()
    qgc_resilient_download(${_args})
    file(CHMOD "${_dest}" FILE_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
    set(${VAR}_PATH "${_dest}" PARENT_SCOPE)
endfunction()

# ============================================================================
# Download Required Tools
# ============================================================================

message(STATUS "QGC: Downloading AppImage build tools...")

if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64")
    set(_LINUXDEPLOY_HASH SHA256=c20cd71e3a4e3b80c3483cef793cda3f4e990aca14014d23c544ca3ce1270b4d)
    set(_APPIMAGETOOL_HASH SHA256=ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0)
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64")
    set(_LINUXDEPLOY_HASH SHA256=620095110d693282b8ebeb244a95b5e911cf8f65f76c88b4b47d16ae6346fcff)
    set(_APPIMAGETOOL_HASH SHA256=f0837e7448a0c1e4e650a93bb3e85802546e60654ef287576f46c71c126a9158)
endif()

download_tool(LINUXDEPLOY https://github.com/linuxdeploy/linuxdeploy/releases/download/1-alpha-20251107-1/linuxdeploy-${CMAKE_SYSTEM_PROCESSOR}.AppImage
    EXPECTED_HASH "${_LINUXDEPLOY_HASH}")
download_tool(APPIMAGETOOL https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-${CMAKE_SYSTEM_PROCESSOR}.AppImage
    EXPECTED_HASH "${_APPIMAGETOOL_HASH}")

# appimagetool 1.9.1 downloads the type2 runtime from GitHub during packaging,
# which fails on offline/restricted builders. Resolve it through the cached
# downloader and pass it explicitly via --runtime-file. A manually placed
# runtime in the build directory is reused when present.
set(APPIMAGE_RUNTIME_PATH "")
foreach(_runtime_candidate
        "${QGC_APPIMAGE_BUILD_DIR}/type2-runtime-${CMAKE_SYSTEM_PROCESSOR}"
        "${QGC_APPIMAGE_BUILD_DIR}/tools/type2-runtime-${CMAKE_SYSTEM_PROCESSOR}")
    if(EXISTS "${_runtime_candidate}")
        set(APPIMAGE_RUNTIME_PATH "${_runtime_candidate}")
        break()
    endif()
endforeach()
if(NOT APPIMAGE_RUNTIME_PATH)
    # Rolling "continuous" release (no hash pin, same as APPIMAGELINT above).
    qgc_resilient_download(
        FILENAME "type2-runtime-${CMAKE_SYSTEM_PROCESSOR}"
        DESTINATION_DIR "${QGC_APPIMAGE_BUILD_DIR}/tools"
        RESULT_VAR APPIMAGE_RUNTIME_PATH
        URLS "https://github.com/AppImage/type2-runtime/releases/download/continuous/runtime-${CMAKE_SYSTEM_PROCESSOR}"
        TIMEOUT 300
        INACTIVITY_TIMEOUT 30
        LOG_TAG "QGC"
    )
    file(CHMOD "${APPIMAGE_RUNTIME_PATH}" FILE_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
endif()
message(STATUS "QGC: Using AppImage runtime: ${APPIMAGE_RUNTIME_PATH}")

# x86_64-only, rolling "continuous" release (no hash pin); skipped when
# QGC_RUN_APPIMAGELINT is OFF (Fedora/Arch, where the compat report is noise).
if(QGC_RUN_APPIMAGELINT AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64")
    download_tool(APPIMAGELINT https://github.com/TheAssassin/appimagelint/releases/download/continuous/appimagelint-${CMAKE_SYSTEM_PROCESSOR}.AppImage)
endif()

# ============================================================================
# Bundle Runtime Dependencies
# ============================================================================

message(STATUS "QGC: Bundling runtime dependencies with linuxdeploy...")

# linuxdeploy can fail to resolve libblas.so.3 on runners where alternatives
# are temporarily inconsistent after cached apt restores.
set(_linuxdeploy_extra_args)
execute_process(
    COMMAND /bin/sh -c "ldconfig -p | awk '/libblas\\.so\\.3/{print $NF; exit}'"
    OUTPUT_VARIABLE _blas_path
    OUTPUT_STRIP_TRAILING_WHITESPACE
)
if(NOT _blas_path)
    # Debian/Ubuntu keep libs under /usr/lib/<multiarch>/; Fedora/Arch/openSUSE
    # use /usr/lib64/ (and Arch has a flat /usr/lib/). Cover all layouts.
    file(GLOB _blas_candidates
        "/usr/lib/*/libblas.so.3"
        "/usr/lib/*/openblas*/libblas.so.3"
        "/usr/lib64/libblas.so.3"
        "/usr/lib64/openblas*/libblas.so.3"
        "/usr/lib/libblas.so.3"
        "/lib/*/libblas.so.3"
        "/lib64/libblas.so.3"
    )
    list(LENGTH _blas_candidates _blas_candidate_count)
    if(_blas_candidate_count GREATER 0)
        list(GET _blas_candidates 0 _blas_path)
    endif()
endif()

if(_blas_path AND EXISTS "${_blas_path}")
    message(STATUS "QGC: Using BLAS runtime dependency: ${_blas_path}")
    list(APPEND _linuxdeploy_extra_args --library "${_blas_path}")
else()
    message(WARNING "QGC: Could not pre-resolve libblas.so.3; linuxdeploy will attempt auto-resolution")
endif()

# linuxdeploy's bundled strip aborts on newer toolchains (Fedora/Arch); keep
# stripping only on the Debian/Ubuntu portable floor where it works.
if(NOT QGC_LINUX_DISTRO_FAMILY STREQUAL "debian")
    set(ENV{NO_STRIP} 1)
endif()

# Samba's private libs live in a non-ldconfig dir, so expose them on
# LD_LIBRARY_PATH for linuxdeploy; the globs are no-ops where samba is absent.
file(GLOB _private_lib_dirs "/usr/lib64/samba" "/usr/lib/samba" "/usr/lib/*/samba")
foreach(_dir IN LISTS _private_lib_dirs)
    set(ENV{LD_LIBRARY_PATH} "${_dir}:$ENV{LD_LIBRARY_PATH}")
endforeach()

# The bundled meta-vr-qgcs AppImage is a nested AppImage/ELF payload. Keep it
# outside AppDir while linuxdeploy runs so its tools do not rewrite the nested
# AppImage runtime; restore it before appimagetool packs AppDir.
set(_qgc_meta_vr_bundled_appimage "${APPDIR_PATH}/usr/share/meta_vr_qgcs/meta-vr-qgcs.AppImage")
set(_qgc_meta_vr_staged_appimage "${QGC_APPIMAGE_BUILD_DIR}/meta-vr-qgcs.AppImage.appimage-stage")
set(_qgc_meta_vr_restore_appimage FALSE)
if(EXISTS "${_qgc_meta_vr_bundled_appimage}")
    file(RENAME "${_qgc_meta_vr_bundled_appimage}" "${_qgc_meta_vr_staged_appimage}")
    set(_qgc_meta_vr_restore_appimage TRUE)
endif()
file(REMOVE "${APPDIR_PATH}/usr/bin/meta-vr-qgcs.AppImage")

execute_process(
    COMMAND "${LINUXDEPLOY_PATH}"
            --appdir "${APPDIR_PATH}"
            --executable "${APPDIR_USR_PATH}/bin/${CMAKE_PROJECT_NAME}"
            --desktop-file "${APPDIR_USR_PATH}/share/applications/${QGC_PACKAGE_NAME}.desktop"
            --custom-apprun "${QGC_APPIMAGE_BUILD_DIR}/AppRun"
            --icon-file "${APPDIR_USR_PATH}/share/icons/hicolor/256x256/apps/${CMAKE_PROJECT_NAME}.png"
            ${_linuxdeploy_extra_args}
    COMMAND_ECHO STDOUT
    COMMAND_ERROR_IS_FATAL ANY
)

if(_qgc_meta_vr_restore_appimage)
    file(MAKE_DIRECTORY "${APPDIR_PATH}/usr/share/meta_vr_qgcs")
    file(RENAME "${_qgc_meta_vr_staged_appimage}" "${_qgc_meta_vr_bundled_appimage}")
    file(CHMOD "${_qgc_meta_vr_bundled_appimage}" FILE_PERMISSIONS
        OWNER_READ OWNER_WRITE OWNER_EXECUTE
        GROUP_READ GROUP_EXECUTE
        WORLD_READ WORLD_EXECUTE)
endif()

# ============================================================================
# Build Final AppImage
# ============================================================================

message(STATUS "QGC: Building AppImage package...")

set(ENV{ARCH} ${CMAKE_SYSTEM_PROCESSOR})
set(ENV{VERSION} ${CMAKE_PROJECT_VERSION})

# --no-appstream: appimagetool's AppStream validation fetches remote URLs (e.g.
# screenshot links), making packaging fail on unrelated web changes. The metainfo
# is already validated offline (appstreamcli validate --no-net) in Install.cmake.
execute_process(
    COMMAND "${APPIMAGETOOL_PATH}" --no-appstream --runtime-file "${APPIMAGE_RUNTIME_PATH}" "${APPDIR_PATH}" "${APPIMAGE_PATH}"
    COMMAND_ECHO STDOUT
    COMMAND_ERROR_IS_FATAL ANY
)

message(STATUS "QGC: AppImage created successfully: ${APPIMAGE_PATH}")

# ============================================================================
# Validation & Linting
# ============================================================================

if(NOT QGC_RUN_APPIMAGELINT)
    message(STATUS "QGC: AppImageLint disabled (QGC_RUN_APPIMAGELINT=OFF), skipping validation")
elseif(EXISTS "${APPIMAGELINT_PATH}")
    message(STATUS "QGC: Running AppImage linter...")
    execute_process(
        COMMAND "${APPIMAGELINT_PATH}" "${APPIMAGE_PATH}"
        RESULT_VARIABLE LINT_RESULT
        COMMAND_ECHO STDOUT
    )
    if(NOT LINT_RESULT EQUAL 0)
        message(WARNING "QGC: AppImageLint reported issues - see output above")
    else()
        message(STATUS "QGC: AppImage passed validation")
    endif()
else()
    message(STATUS "QGC: AppImageLint not available, skipping validation")
endif()
