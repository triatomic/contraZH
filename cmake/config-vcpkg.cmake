# Contains options for VCPKG features

option(RTS_BUILD_OPTION_FFMPEG "Enable FFmpeg support" OFF)
if(RTS_BUILD_OPTION_FFMPEG)
    list(APPEND VCPKG_MANIFEST_FEATURES "ffmpeg")
endif()

if(RTS_BUILD_GENERALS_ONLINE)
    list(APPEND VCPKG_MANIFEST_FEATURES "genonline")
    list(APPEND VCPKG_OVERLAY_PORTS "${CMAKE_SOURCE_DIR}/GenOnline/cmake/ports")
    include(${CMAKE_SOURCE_DIR}/GenOnline/cmake/config-vcpkg.cmake)
elseif(RTS_BUILD_64BIT)
    # Miles and Bink have no 64-bit version, so sound and movies come from GenOnline's OpenAL and FFmpeg backend.
    list(APPEND VCPKG_OVERLAY_PORTS "${CMAKE_SOURCE_DIR}/GenOnline/cmake/ports")
    include(${CMAKE_SOURCE_DIR}/GenOnline/cmake/config-vcpkg.cmake)
endif()

option(RTS_BUILD_OPTION_PROFILE_TRACY "Build code with Tracy profiling enabled." OFF)
if(RTS_BUILD_OPTION_PROFILE_TRACY)
    list(APPEND VCPKG_MANIFEST_FEATURES "tracy")
endif()
