# Direct3D 9 comes from the Windows SDK, so there is nothing to fetch.
# D3DX is deliberately not used; its only distribution is an import library needing
# the deprecated d3dx9_43.dll at runtime.

add_library(d3d9lib INTERFACE)

target_link_libraries(d3d9lib INTERFACE d3d9 dinput8 dxguid)

if(MSVC)
    target_link_options(d3d9lib INTERFACE /NODEFAULTLIB:libci.lib)

    if(CMAKE_CXX_COMPILER_VERSION VERSION_GREATER "12.0.8804")
        target_link_libraries(d3d9lib INTERFACE legacy_stdio_definitions)
        if(NOT RTS_BUILD_64BIT)
            target_link_options(d3d9lib INTERFACE /SAFESEH:NO)
        endif()
    endif()
endif()

# Consumers name the D3D8 targets so that the per-target CMakeLists merge cleanly from upstream.
add_library(d3d8lib ALIAS d3d9lib)
add_library(d3d8 ALIAS d3d9lib)
add_library(d3dx8 INTERFACE)
