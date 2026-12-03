set(OPUS_BUILD_SHARED_LIBRARY OFF CACHE BOOL "Build Opus as a static library" FORCE)
set(OPUS_BUILD_TESTING OFF CACHE BOOL "Disable Opus tests" FORCE)
set(OPUS_BUILD_PROGRAMS OFF CACHE BOOL "Disable Opus programs" FORCE)
set(OPUS_INSTALL_PKG_CONFIG_MODULE OFF CACHE BOOL "Disable the Opus pkg-config module" FORCE)
set(OPUS_INSTALL_CMAKE_CONFIG_MODULE OFF CACHE BOOL "Disable the Opus CMake config module" FORCE)

FetchContent_Declare(
    opus
    GIT_REPOSITORY https://github.com/xiph/opus.git
    GIT_TAG        ddbe48383984d56acd9e1ab6a090c54ca6b735a6 # v1.5.2
    EXCLUDE_FROM_ALL
)

FetchContent_MakeAvailable(opus)
