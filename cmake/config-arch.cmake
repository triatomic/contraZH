# Selects 32-bit or 64-bit output. Include before project(), then call rts_check_arch() after it.
option(RTS_BUILD_64BIT "Build the 64-bit Zero Hour game, WorldBuilder and W3DView instead of the 32-bit targets." OFF)

# W3DView looks for Qt in these folders in order. The static one goes into the exe and leaves no DLLs to ship.
if(RTS_BUILD_64BIT)
    set(RTS_ARCH_NAME x64)
    # Both architectures can be deployed to the same folder.
    set(RTS_ARCH_SUFFIX "_x64")
    set(RTS_QT5_HINT "C:/Qt/5.15-static-x64/x64-windows-static-md" "C:/Qt/5.15.2/msvc2019_64")
else()
    set(RTS_ARCH_NAME Win32)
    set(RTS_ARCH_SUFFIX "")
    set(RTS_QT5_HINT "C:/Qt/5.15-static/x86-windows-static-md" "C:/Qt/5.15.2/msvc2019")
endif()

# Visual Studio generators take the architecture from the platform, Ninja takes it from the compiler environment.
if(CMAKE_GENERATOR MATCHES "Visual Studio" AND NOT CMAKE_GENERATOR_PLATFORM)
    set(CMAKE_GENERATOR_PLATFORM ${RTS_ARCH_NAME} CACHE STRING "Target platform" FORCE)
endif()

if(RTS_BUILD_64BIT)
    # The remaining tools are 32-bit only.
    set(RTS_BUILD_ZEROHOUR ON)
    set(RTS_BUILD_ZEROHOUR_TOOLS ON)
    set(RTS_BUILD_ZEROHOUR_EXTRAS OFF)
    set(RTS_BUILD_GENERALS OFF)
    set(RTS_BUILD_CORE_TOOLS OFF)
    set(RTS_BUILD_CORE_EXTRAS OFF)

    if(RTS_BUILD_GENERALS_ONLINE)
        # Miles and Bink are 32-bit, and with a tool in the build GenOnline would link them again.
        set(RTS_BUILD_ZEROHOUR_TOOLS OFF)
        set(RTS_BUILD_OPTION_LEGACY_MEDIA OFF)
        set(RTS_BUILD_OPTION_MODERN_MEDIA ON)
    endif()
endif()

macro(rts_check_arch)
    if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
        if(RTS_BUILD_64BIT AND NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
            message(FATAL_ERROR "RTS_BUILD_64BIT is ON but the compiler targets 32-bit. Configure from an x64 developer prompt (vcvarsall x64) in a new build folder.")
        elseif(NOT RTS_BUILD_64BIT AND NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
            message(FATAL_ERROR "RTS_BUILD_64BIT is OFF but the compiler targets 64-bit. Configure from an x86 developer prompt (vcvarsall x86), or set -DRTS_BUILD_64BIT=ON to build the 64-bit targets.")
        endif()
    endif()
    if(RTS_BUILD_64BIT AND RTS_BUILD_OPTION_PROFILE)
        message(FATAL_ERROR "RTS_BUILD_64BIT cannot be combined with RTS_BUILD_OPTION_PROFILE. The function profiler is x86 assembly.")
    endif()
endmacro()
