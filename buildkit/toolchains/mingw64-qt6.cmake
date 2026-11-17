# ==============================================================================
# mingw64-qt6.cmake - CMake Toolchain for MinGW-w64 x86_64 Cross-Compilation
# Part of qt-buildkit
# ==============================================================================

set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

# Target triple
set(TOOLCHAIN_PREFIX "x86_64-w64-mingw32")

set(CMAKE_C_COMPILER   "${TOOLCHAIN_PREFIX}-gcc")
set(CMAKE_CXX_COMPILER "${TOOLCHAIN_PREFIX}-g++")
set(CMAKE_RC_COMPILER  "${TOOLCHAIN_PREFIX}-windres")

# Locate MinGW sysroot
if(DEFINED ENV{MINGW_PREFIX} AND IS_DIRECTORY "$ENV{MINGW_PREFIX}")
    set(MINGW_SYSROOT "$ENV{MINGW_PREFIX}")
elseif(IS_DIRECTORY "/usr/x86_64-w64-mingw32/sys-root/mingw")
    set(MINGW_SYSROOT "/usr/x86_64-w64-mingw32/sys-root/mingw")
elseif(IS_DIRECTORY "/usr/x86_64-w64-mingw32")
    set(MINGW_SYSROOT "/usr/x86_64-w64-mingw32")
endif()

if(DEFINED MINGW_SYSROOT)
    set(CMAKE_SYSROOT "${MINGW_SYSROOT}")
    set(CMAKE_FIND_ROOT_PATH "${MINGW_SYSROOT}")
    
    # Help CMake locate Qt6 and OpenSSL within the MinGW sysroot
    list(APPEND CMAKE_PREFIX_PATH 
        "${MINGW_SYSROOT}"
        "${MINGW_SYSROOT}/lib/cmake/Qt6"
        "${MINGW_SYSROOT}/lib64/cmake/Qt6"
    )
    set(OPENSSL_ROOT_DIR "${MINGW_SYSROOT}")
endif()

# Search rules: host programs, target headers/libraries
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
