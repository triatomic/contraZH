# Build tools

# Build useful tool binaries.
if(RTS_BUILD_ZEROHOUR_TOOLS)
    if(NOT RTS_BUILD_64BIT)
        add_subdirectory(GUIEdit)
        add_subdirectory(ImagePacker)
        add_subdirectory(MapCacheBuilder)
        add_subdirectory(wdump)
    endif()
    add_subdirectory(W3DView)
    add_subdirectory(WorldBuilder)
endif()

# Build less useful tool/test binaries.
if(RTS_BUILD_ZEROHOUR_EXTRAS)
    add_subdirectory(Autorun)
    add_subdirectory(Launcher)
    add_subdirectory(PATCHGET)
endif()
