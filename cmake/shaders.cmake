# Compiles the HLSL shaders the shadow map needs into the same .vso/.pso blobs the
# engine already loads at runtime. Compiling here rather than at runtime keeps
# d3dcompiler out of the 32-bit process and turns shader errors into build errors.

find_program(RTS_FXC_EXECUTABLE
    NAMES fxc
    HINTS
        "$ENV{WindowsSdkVerBinPath}/x64"
        "$ENV{WindowsSdkVerBinPath}/x86"
        "$ENV{WindowsSdkDir}/bin/${CMAKE_VS_WINDOWS_TARGET_PLATFORM_VERSION}/x64"
        "$ENV{WindowsSdkDir}/bin/${CMAKE_VS_WINDOWS_TARGET_PLATFORM_VERSION}/x86"
    PATHS
        "C:/Program Files (x86)/Windows Kits/10/bin"
    PATH_SUFFIXES
        x64 x86
)

if(NOT RTS_FXC_EXECUTABLE)
    # Globbing the versioned SDK directories is the fallback when the environment
    # does not name one.
    file(GLOB RTS_SDK_BIN_DIRS "C:/Program Files (x86)/Windows Kits/10/bin/10.*")
    list(REVERSE RTS_SDK_BIN_DIRS)
    foreach(dir ${RTS_SDK_BIN_DIRS})
        if(EXISTS "${dir}/x64/fxc.exe")
            set(RTS_FXC_EXECUTABLE "${dir}/x64/fxc.exe")
            break()
        endif()
    endforeach()
endif()

if(NOT RTS_FXC_EXECUTABLE)
    set(RTS_SHADERS_AVAILABLE FALSE CACHE INTERNAL "")
    message(FATAL_ERROR "fxc not found. The D3D9 backend links its compiled shaders into the executables, so it needs fxc from the Windows 10 SDK.")
endif()

message(STATUS "Shader compiler: ${RTS_FXC_EXECUTABLE}")
set(RTS_SHADERS_AVAILABLE TRUE CACHE INTERNAL "")

# Shaders land in the build root's shaders folder. The exe carries them all, so a copy in the game folder only overrides them.
set(RTS_SHADER_OUTPUT_DIR "${CMAKE_BINARY_DIR}/shaders")
file(MAKE_DIRECTORY "${RTS_SHADER_OUTPUT_DIR}")

# rts_add_shader(<source.hlsl> <profile> <entry point> <output name> [NAME=VALUE ...])
function(rts_add_shader SOURCE PROFILE ENTRY OUTPUT)
    set(src "${CMAKE_SOURCE_DIR}/${SOURCE}")
    set(dst "${RTS_SHADER_OUTPUT_DIR}/${OUTPUT}")

    set(defines "")
    foreach(define ${ARGN})
        list(APPEND defines /D ${define})
    endforeach()

    add_custom_command(
        OUTPUT "${dst}"
        COMMAND "${RTS_FXC_EXECUTABLE}" /nologo /T ${PROFILE} /E ${ENTRY} ${defines} /Fo "${dst}" "${src}"
        DEPENDS "${src}" ${RTS_SHADER_INCLUDES}
        COMMENT "Compiling ${OUTPUT} (${PROFILE})"
        VERBATIM
    )

    set(outputs "${dst}")

    # Every lit shader gets a twin that draws only the lights, which W3DShaderManager loads under DynamicLightsDebug.
    if("LIGHTS=1" IN_LIST ARGN)
        string(REGEX REPLACE "\\.pso$" "lightsdebug.pso" debugOutput "${OUTPUT}")
        set(debugDst "${RTS_SHADER_OUTPUT_DIR}/${debugOutput}")
        add_custom_command(
            OUTPUT "${debugDst}"
            COMMAND "${RTS_FXC_EXECUTABLE}" /nologo /T ${PROFILE} /E ${ENTRY} ${defines} /D LIGHTS_DEBUG=1 /Fo "${debugDst}" "${src}"
            DEPENDS "${src}" ${RTS_SHADER_INCLUDES}
            COMMENT "Compiling ${debugOutput} (${PROFILE})"
            VERBATIM
        )
        list(APPEND outputs "${debugDst}")

        # A clustered shader takes every light in one pass, so it has no extra light passes.
        set(extraDebugs 0 1)
        if("CLUSTERED=1" IN_LIST ARGN)
            set(extraDebugs "")
        endif()
        foreach(debug IN LISTS extraDebugs)
            if(debug)
                set(extraSuffix "extralightsdebug.pso")
            else()
                set(extraSuffix "extralights.pso")
            endif()
            string(REGEX REPLACE "\\.pso$" "${extraSuffix}" extraOutput "${OUTPUT}")
            set(extraDst "${RTS_SHADER_OUTPUT_DIR}/${extraOutput}")
            add_custom_command(
                OUTPUT "${extraDst}"
                COMMAND "${RTS_FXC_EXECUTABLE}" /nologo /T ${PROFILE} /E ${ENTRY} ${defines} /D LIGHTS_ONLY=1 /D LIGHTS_DEBUG=${debug} /Fo "${extraDst}" "${src}"
                DEPENDS "${src}" ${RTS_SHADER_INCLUDES}
                COMMENT "Compiling ${extraOutput} (${PROFILE})"
                VERBATIM
            )
            list(APPEND outputs "${extraDst}")
        endforeach()

        # Terrain and roads past their first lights draw the rest from the ground's light grid in one pass.
        if("${SOURCE}" MATCHES "(terrain|road)shadow\\.hlsl$")
            foreach(debug 0 1)
                if(debug)
                    set(gridSuffix "gridlightsdebug.pso")
                else()
                    set(gridSuffix "gridlights.pso")
                endif()
                string(REGEX REPLACE "\\.pso$" "${gridSuffix}" gridOutput "${OUTPUT}")
                set(gridDst "${RTS_SHADER_OUTPUT_DIR}/${gridOutput}")
                add_custom_command(
                    OUTPUT "${gridDst}"
                    COMMAND "${RTS_FXC_EXECUTABLE}" /nologo /T ps_3_0 /E ${ENTRY} ${defines} /D CLUSTERED=1 /D LIGHTS_ONLY=1 /D LIGHTS_DEBUG=${debug} /Fo "${gridDst}" "${src}"
                    DEPENDS "${src}" ${RTS_SHADER_INCLUDES}
                    COMMENT "Compiling ${gridOutput} (ps_3_0)"
                    VERBATIM
                )
                list(APPEND outputs "${gridDst}")
            endforeach()
        endif()
    endif()

    set(RTS_SHADER_OUTPUTS ${RTS_SHADER_OUTPUTS} ${outputs} PARENT_SCOPE)
endfunction()

set(RTS_SHADER_DIR "Core/GameEngineDevice/Source/W3DDevice/GameClient/Shaders")

# Every shader rebuilds when a shared include changes, since fxc reports no dependencies.
set(RTS_SHADER_INCLUDES
    "${CMAKE_SOURCE_DIR}/${RTS_SHADER_DIR}/shadowreceive.hlsli"
    "${CMAKE_SOURCE_DIR}/${RTS_SHADER_DIR}/pointlights.hlsli"
    "${CMAKE_SOURCE_DIR}/${RTS_SHADER_DIR}/gpulights.hlsli"
    "${CMAKE_SOURCE_DIR}/${RTS_SHADER_DIR}/skybox.hlsli"
    "${CMAKE_SOURCE_DIR}/${RTS_SHADER_DIR}/groundnoise.hlsli"
    "${CMAKE_SOURCE_DIR}/${RTS_SHADER_DIR}/heightblend.hlsli"
    "${CMAKE_SOURCE_DIR}/${RTS_SHADER_DIR}/terrainglint.hlsli"
    "${CMAKE_SOURCE_DIR}/${RTS_SHADER_DIR}/foliage.hlsli")

rts_add_shader("${RTS_SHADER_DIR}/shadowdepth.hlsl"   ps_2_0 mainPackedPS  shadowdepthpacked.pso)
rts_add_shader("${RTS_SHADER_DIR}/instancedepth.hlsl" vs_2_0 main instancedepth.vso             PACKED=0)
rts_add_shader("${RTS_SHADER_DIR}/instancedepth.hlsl" vs_2_0 main instancedepthpacked.vso       PACKED=1)
rts_add_shader("${RTS_SHADER_DIR}/instancemain.hlsl"  vs_2_0 main instancemain.vso)
rts_add_shader("${RTS_SHADER_DIR}/particlebillboard.hlsl" vs_2_0 main particlebillboard.vso)
rts_add_shader("${RTS_SHADER_DIR}/instancedepth.hlsl" vs_2_0 main skindepth.vso                 PACKED=0 SKINNED=1)
rts_add_shader("${RTS_SHADER_DIR}/instancedepth.hlsl" vs_2_0 main skindepthpacked.vso           PACKED=1 SKINNED=1)
rts_add_shader("${RTS_SHADER_DIR}/instancemain.hlsl"  vs_2_0 main skinmain.vso                  SKINNED=1)
rts_add_shader("${RTS_SHADER_DIR}/instancedepth.hlsl" vs_2_0 main foliagedepth.vso              PACKED=0 FOLIAGE=1)
rts_add_shader("${RTS_SHADER_DIR}/instancedepth.hlsl" vs_2_0 main foliagedepthpacked.vso        PACKED=1 FOLIAGE=1)
rts_add_shader("${RTS_SHADER_DIR}/instancemain.hlsl"  vs_2_0 main foliagemain.vso               FOLIAGE=1)
rts_add_shader("${RTS_SHADER_DIR}/instancemain.hlsl"  vs_3_0 main foliagemain3.vso              WORLD_POSITION=1 FOLIAGE=1)
# The depth spike checks a shader model 3 pass lands on the vs_2_0 base pass's depth, with a vs_2_0 control.
rts_add_shader("${RTS_SHADER_DIR}/instancemain.hlsl"  vs_3_0 main instancemain3.vso             WORLD_POSITION=1)
rts_add_shader("${RTS_SHADER_DIR}/depthspike.hlsl"    ps_3_0 main depthspike3.pso)
rts_add_shader("${RTS_SHADER_DIR}/depthspike.hlsl"    ps_2_0 main depthspike2.pso)
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_0 main terrainshadow.pso             NOISE_COUNT=0 PACKED=0)
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_0 main terrainshadownoise.pso        NOISE_COUNT=1 PACKED=0)
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_0 main terrainshadowpacked.pso       NOISE_COUNT=0 PACKED=1)
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_0 main terrainshadownoisepacked.pso  NOISE_COUNT=1 PACKED=1)
# The ground noise leaves the shadowed variants with it too long for ps_2_0.
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_a main terrainshadownoise2.pso       NOISE_COUNT=2 PACKED=0)
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_a main terrainshadownoise2packed.pso NOISE_COUNT=2 PACKED=1)
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_a main terrainemissive.pso NOISE_COUNT=0 SHADOWED=0 GLINT=0 EMISSIVE_ONLY=1)
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_a main terrainemissiveseabed.pso NOISE_COUNT=0 SHADOWED=0 GLINT=0 SEABED=1 EMISSIVE_ONLY=1)
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_0 main terrainnoshadow.pso           NOISE_COUNT=0 SHADOWED=0 PACKED=0)
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_0 main terrainnoisenoshadow.pso      NOISE_COUNT=1 SHADOWED=0 PACKED=0)
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_0 main terrainnoise2noshadow.pso      NOISE_COUNT=2 SHADOWED=0 PACKED=0)
# The terrain normal map variants take derivatives, which ps_2_0 lacks.
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_a main terrainbump.pso                 NOISE_COUNT=0 SHADOWED=1 PACKED=0 BUMP=1)
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_a main terrainbumpnoise.pso            NOISE_COUNT=1 SHADOWED=1 PACKED=0 BUMP=1)
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_a main terrainbumpnoise2.pso           NOISE_COUNT=2 SHADOWED=1 PACKED=0 BUMP=1)
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_a main terrainbumppacked.pso           NOISE_COUNT=0 SHADOWED=1 PACKED=1 BUMP=1)
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_a main terrainbumpnoisepacked.pso      NOISE_COUNT=1 SHADOWED=1 PACKED=1 BUMP=1)
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_a main terrainbumpnoise2packed.pso     NOISE_COUNT=2 SHADOWED=1 PACKED=1 BUMP=1)
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_a main terrainbumpnoshadow.pso         NOISE_COUNT=0 SHADOWED=0 PACKED=0 BUMP=1)
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_a main terrainbumpnoisenoshadow.pso    NOISE_COUNT=1 SHADOWED=0 PACKED=0 BUMP=1)
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_a main terrainbumpnoise2noshadow.pso   NOISE_COUNT=2 SHADOWED=0 PACKED=0 BUMP=1)
# The point light variants need ps_2_a for their length.
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_a main terrainlitnoshadow.pso         NOISE_COUNT=0 SHADOWED=0 PACKED=0 BUMP=0 LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_a main terrainlit.pso                 NOISE_COUNT=0 SHADOWED=1 PACKED=0 BUMP=0 LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_a main terrainlitpacked.pso           NOISE_COUNT=0 SHADOWED=1 PACKED=1 BUMP=0 LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_a main terrainlitnoisenoshadow.pso    NOISE_COUNT=1 SHADOWED=0 PACKED=0 BUMP=0 LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_a main terrainlitnoise.pso            NOISE_COUNT=1 SHADOWED=1 PACKED=0 BUMP=0 LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_a main terrainlitnoisepacked.pso      NOISE_COUNT=1 SHADOWED=1 PACKED=1 BUMP=0 LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_a main terrainlitnoise2noshadow.pso   NOISE_COUNT=2 SHADOWED=0 PACKED=0 BUMP=0 LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_a main terrainlitnoise2.pso           NOISE_COUNT=2 SHADOWED=1 PACKED=0 BUMP=0 LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_a main terrainlitnoise2packed.pso     NOISE_COUNT=2 SHADOWED=1 PACKED=1 BUMP=0 LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_a main terrainlitbumpnoshadow.pso     NOISE_COUNT=0 SHADOWED=0 PACKED=0 BUMP=1 LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_a main terrainlitbump.pso             NOISE_COUNT=0 SHADOWED=1 PACKED=0 BUMP=1 LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_a main terrainlitbumppacked.pso       NOISE_COUNT=0 SHADOWED=1 PACKED=1 BUMP=1 LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_a main terrainlitbumpnoisenoshadow.pso NOISE_COUNT=1 SHADOWED=0 PACKED=0 BUMP=1 LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_a main terrainlitbumpnoise.pso        NOISE_COUNT=1 SHADOWED=1 PACKED=0 BUMP=1 LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_a main terrainlitbumpnoisepacked.pso  NOISE_COUNT=1 SHADOWED=1 PACKED=1 BUMP=1 LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_a main terrainlitbumpnoise2noshadow.pso NOISE_COUNT=2 SHADOWED=0 PACKED=0 BUMP=1 LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_a main terrainlitbumpnoise2.pso       NOISE_COUNT=2 SHADOWED=1 PACKED=0 BUMP=1 LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_a main terrainlitbumpnoise2packed.pso NOISE_COUNT=2 SHADOWED=1 PACKED=1 BUMP=1 LIGHTS=1)
# Every terrain variant again with the seabed's hex tiling, named seabed[lit][bump][noise|noise2][packed|noshadow].pso.
foreach(RTS_SEABED_LIT 0 1)
    foreach(RTS_SEABED_BUMP 0 1)
        foreach(RTS_SEABED_NOISE 0 1 2)
            foreach(RTS_SEABED_SHADOW shadowed packed noshadow)
                set(name "seabed")
                if(RTS_SEABED_LIT)
                    string(APPEND name "lit")
                endif()
                if(RTS_SEABED_BUMP)
                    string(APPEND name "bump")
                endif()
                if(RTS_SEABED_NOISE EQUAL 1)
                    string(APPEND name "noise")
                elseif(RTS_SEABED_NOISE EQUAL 2)
                    string(APPEND name "noise2")
                endif()
                set(shadowed 1)
                set(packed 0)
                if(RTS_SEABED_SHADOW STREQUAL "packed")
                    string(APPEND name "packed")
                    set(packed 1)
                elseif(RTS_SEABED_SHADOW STREQUAL "noshadow")
                    string(APPEND name "noshadow")
                    set(shadowed 0)
                endif()
                rts_add_shader("${RTS_SHADER_DIR}/terrainshadow.hlsl" ps_2_a main ${name}.pso NOISE_COUNT=${RTS_SEABED_NOISE}
                    SHADOWED=${shadowed} PACKED=${packed} BUMP=${RTS_SEABED_BUMP} LIGHTS=${RTS_SEABED_LIT} SEABED=1)
            endforeach()
        endforeach()
    endforeach()
endforeach()
rts_add_shader("${RTS_SHADER_DIR}/roadshadow.hlsl"    ps_2_0 main roadshadow.pso                NOISE_COUNT=0 PACKED=0)
rts_add_shader("${RTS_SHADER_DIR}/roadshadow.hlsl"    ps_2_a main roadshadownoise.pso           NOISE_COUNT=1 PACKED=0)
rts_add_shader("${RTS_SHADER_DIR}/roadshadow.hlsl"    ps_2_0 main roadshadowpacked.pso          NOISE_COUNT=0 PACKED=1)
rts_add_shader("${RTS_SHADER_DIR}/roadshadow.hlsl"    ps_2_0 main roadshadownoisepacked.pso     NOISE_COUNT=1 PACKED=1)
# The ground noise leaves the shadowed variants with it too long for ps_2_0.
rts_add_shader("${RTS_SHADER_DIR}/roadshadow.hlsl"    ps_2_a main roadshadownoise2.pso          NOISE_COUNT=2 PACKED=0)
rts_add_shader("${RTS_SHADER_DIR}/roadshadow.hlsl"    ps_2_a main roadshadownoise2packed.pso    NOISE_COUNT=2 PACKED=1)
rts_add_shader("${RTS_SHADER_DIR}/roadshadow.hlsl"    ps_2_0 main roadnoshadow.pso              NOISE_COUNT=0 SHADOWED=0 PACKED=0)
rts_add_shader("${RTS_SHADER_DIR}/roadshadow.hlsl"    ps_2_0 main roadnoisenoshadow.pso         NOISE_COUNT=1 SHADOWED=0 PACKED=0)
rts_add_shader("${RTS_SHADER_DIR}/roadshadow.hlsl"    ps_2_0 main roadnoise2noshadow.pso        NOISE_COUNT=2 SHADOWED=0 PACKED=0)
# The point light variants need ps_2_a for their length.
rts_add_shader("${RTS_SHADER_DIR}/roadshadow.hlsl"    ps_2_a main roadlitnoshadow.pso           NOISE_COUNT=0 SHADOWED=0 PACKED=0 LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/roadshadow.hlsl"    ps_2_a main roadlit.pso                   NOISE_COUNT=0 SHADOWED=1 PACKED=0 LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/roadshadow.hlsl"    ps_2_a main roadlitpacked.pso             NOISE_COUNT=0 SHADOWED=1 PACKED=1 LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/roadshadow.hlsl"    ps_2_a main roadlitnoisenoshadow.pso      NOISE_COUNT=1 SHADOWED=0 PACKED=0 LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/roadshadow.hlsl"    ps_2_a main roadlitnoise.pso              NOISE_COUNT=1 SHADOWED=1 PACKED=0 LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/roadshadow.hlsl"    ps_2_a main roadlitnoisepacked.pso        NOISE_COUNT=1 SHADOWED=1 PACKED=1 LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/roadshadow.hlsl"    ps_2_a main roadlitnoise2noshadow.pso     NOISE_COUNT=2 SHADOWED=0 PACKED=0 LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/roadshadow.hlsl"    ps_2_a main roadlitnoise2.pso             NOISE_COUNT=2 SHADOWED=1 PACKED=0 LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/roadshadow.hlsl"    ps_2_a main roadlitnoise2packed.pso       NOISE_COUNT=2 SHADOWED=1 PACKED=1 LIGHTS=1)
# The sun's glint alone, for terrain and road draws without bumps or lights, named <terrain|road>glint[noise|noise2][packed|noshadow].pso.
foreach(RTS_GLINT_GROUND terrain road)
    foreach(RTS_GLINT_NOISE 0 1 2)
        foreach(RTS_GLINT_SHADOW shadowed packed noshadow)
            set(name "${RTS_GLINT_GROUND}glint")
            if(RTS_GLINT_NOISE EQUAL 1)
                string(APPEND name "noise")
            elseif(RTS_GLINT_NOISE EQUAL 2)
                string(APPEND name "noise2")
            endif()
            set(shadowed 1)
            set(packed 0)
            if(RTS_GLINT_SHADOW STREQUAL "packed")
                string(APPEND name "packed")
                set(packed 1)
            elseif(RTS_GLINT_SHADOW STREQUAL "noshadow")
                string(APPEND name "noshadow")
                set(shadowed 0)
            endif()
            if(RTS_GLINT_GROUND STREQUAL "terrain")
                set(source "terrainshadow.hlsl")
            else()
                set(source "roadshadow.hlsl")
            endif()
            rts_add_shader("${RTS_SHADER_DIR}/${source}" ps_2_a main ${name}.pso NOISE_COUNT=${RTS_GLINT_NOISE}
                SHADOWED=${shadowed} PACKED=${packed} GLINT=1)
        endforeach()
    endforeach()
endforeach()
# Roads and blend tiles with a normal map, and roads bumped from their brightness, named
# road[lit]<bump|derived>[noise|noise2][packed|noshadow].pso.
foreach(RTS_ROAD_BUMP_KIND 1 2)
    foreach(RTS_ROAD_BUMP_LIT 0 1)
        foreach(RTS_ROAD_BUMP_NOISE 0 1 2)
            foreach(RTS_ROAD_BUMP_SHADOW shadowed packed noshadow)
                set(name "road")
                if(RTS_ROAD_BUMP_LIT)
                    string(APPEND name "lit")
                endif()
                if(RTS_ROAD_BUMP_KIND EQUAL 1)
                    string(APPEND name "bump")
                else()
                    string(APPEND name "derived")
                endif()
                if(RTS_ROAD_BUMP_NOISE EQUAL 1)
                    string(APPEND name "noise")
                elseif(RTS_ROAD_BUMP_NOISE EQUAL 2)
                    string(APPEND name "noise2")
                endif()
                set(shadowed 1)
                set(packed 0)
                if(RTS_ROAD_BUMP_SHADOW STREQUAL "packed")
                    string(APPEND name "packed")
                    set(packed 1)
                elseif(RTS_ROAD_BUMP_SHADOW STREQUAL "noshadow")
                    string(APPEND name "noshadow")
                    set(shadowed 0)
                endif()
                rts_add_shader("${RTS_SHADER_DIR}/roadshadow.hlsl" ps_2_a main ${name}.pso NOISE_COUNT=${RTS_ROAD_BUMP_NOISE}
                    SHADOWED=${shadowed} PACKED=${packed} BUMP=${RTS_ROAD_BUMP_KIND} LIGHTS=${RTS_ROAD_BUMP_LIT})
            endforeach()
        endforeach()
    endforeach()
endforeach()
rts_add_shader("${RTS_SHADER_DIR}/flatterrain.hlsl"   ps_2_a main flatterrainlit1.pso           TEXTURE_COUNT=1 LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/flatterrain.hlsl"   ps_2_a main flatterrainlit2.pso           TEXTURE_COUNT=2 LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/flatterrain.hlsl"   ps_2_a main flatterrainlit3.pso           TEXTURE_COUNT=3 LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/flatterrain.hlsl"   ps_2_a main flatterrainlit4.pso           TEXTURE_COUNT=4 LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/pointlightpass.hlsl" ps_2_a main pointlightpass.pso LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/shadowmultiply.hlsl" ps_2_0 main shadowmultiply.pso           PACKED=0 CLOUD=0)
rts_add_shader("${RTS_SHADER_DIR}/shadowmultiply.hlsl" ps_2_0 main shadowmultiplypacked.pso     PACKED=1 CLOUD=0)
rts_add_shader("${RTS_SHADER_DIR}/shadowmultiply.hlsl" ps_2_0 main shadowmultiplycloud.pso      PACKED=0 CLOUD=1)
rts_add_shader("${RTS_SHADER_DIR}/shadowmultiply.hlsl" ps_2_0 main shadowmultiplycloudpacked.pso PACKED=1 CLOUD=1)
rts_add_shader("${RTS_SHADER_DIR}/specular.hlsl"       ps_2_0 main specular.pso                 SHADOWED=1 PACKED=0)
rts_add_shader("${RTS_SHADER_DIR}/specular.hlsl"       ps_2_0 main specularpacked.pso           SHADOWED=1 PACKED=1)
rts_add_shader("${RTS_SHADER_DIR}/specular.hlsl"       ps_2_0 main specularnoshadow.pso         SHADOWED=0 PACKED=0)
# The bumped variants take derivatives, which ps_2_0 lacks.
rts_add_shader("${RTS_SHADER_DIR}/specular.hlsl"       ps_2_a main specularderived.pso          SHADOWED=1 PACKED=0 BUMP=1)
rts_add_shader("${RTS_SHADER_DIR}/specular.hlsl"       ps_2_a main specularderivedpacked.pso    SHADOWED=1 PACKED=1 BUMP=1)
rts_add_shader("${RTS_SHADER_DIR}/specular.hlsl"       ps_2_a main specularderivednoshadow.pso  SHADOWED=0 PACKED=0 BUMP=1)
rts_add_shader("${RTS_SHADER_DIR}/specular.hlsl"       ps_2_a main specularnormal.pso           SHADOWED=1 PACKED=0 BUMP=2)
rts_add_shader("${RTS_SHADER_DIR}/specular.hlsl"       ps_2_a main specularnormalpacked.pso     SHADOWED=1 PACKED=1 BUMP=2)
rts_add_shader("${RTS_SHADER_DIR}/specular.hlsl"       ps_2_a main specularnormalnoshadow.pso   SHADOWED=0 PACKED=0 BUMP=2)
rts_add_shader("${RTS_SHADER_DIR}/specular.hlsl"       ps_2_a main specularlit.pso                SHADOWED=1 PACKED=0 BUMP=0 LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/specular.hlsl"       ps_2_a main specularlitpacked.pso          SHADOWED=1 PACKED=1 BUMP=0 LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/specular.hlsl"       ps_2_a main specularlitnoshadow.pso        SHADOWED=0 PACKED=0 BUMP=0 LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/specular.hlsl"       ps_2_a main specularlitderived.pso         SHADOWED=1 PACKED=0 BUMP=1 LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/specular.hlsl"       ps_2_a main specularlitderivedpacked.pso   SHADOWED=1 PACKED=1 BUMP=1 LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/specular.hlsl"       ps_2_a main specularlitderivednoshadow.pso SHADOWED=0 PACKED=0 BUMP=1 LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/specular.hlsl"       ps_2_a main specularlitnormal.pso          SHADOWED=1 PACKED=0 BUMP=2 LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/specular.hlsl"       ps_2_a main specularlitnormalpacked.pso    SHADOWED=1 PACKED=1 BUMP=2 LIGHTS=1)
rts_add_shader("${RTS_SHADER_DIR}/specular.hlsl"       ps_2_a main specularlitnormalnoshadow.pso  SHADOWED=0 PACKED=0 BUMP=2 LIGHTS=1)
# GPU lighting's lit passes, drawn through instancemain3.vso.
rts_add_shader("${RTS_SHADER_DIR}/specular.hlsl"       ps_3_0 main specularclustered.pso                SHADOWED=1 PACKED=0 BUMP=0 LIGHTS=1 CLUSTERED=1)
rts_add_shader("${RTS_SHADER_DIR}/specular.hlsl"       ps_3_0 main specularclusteredpacked.pso          SHADOWED=1 PACKED=1 BUMP=0 LIGHTS=1 CLUSTERED=1)
rts_add_shader("${RTS_SHADER_DIR}/specular.hlsl"       ps_3_0 main specularclusterednoshadow.pso        SHADOWED=0 PACKED=0 BUMP=0 LIGHTS=1 CLUSTERED=1)
rts_add_shader("${RTS_SHADER_DIR}/specular.hlsl"       ps_3_0 main specularclusteredderived.pso         SHADOWED=1 PACKED=0 BUMP=1 LIGHTS=1 CLUSTERED=1)
rts_add_shader("${RTS_SHADER_DIR}/specular.hlsl"       ps_3_0 main specularclusteredderivedpacked.pso   SHADOWED=1 PACKED=1 BUMP=1 LIGHTS=1 CLUSTERED=1)
rts_add_shader("${RTS_SHADER_DIR}/specular.hlsl"       ps_3_0 main specularclusteredderivednoshadow.pso SHADOWED=0 PACKED=0 BUMP=1 LIGHTS=1 CLUSTERED=1)
rts_add_shader("${RTS_SHADER_DIR}/specular.hlsl"       ps_3_0 main specularclusterednormal.pso          SHADOWED=1 PACKED=0 BUMP=2 LIGHTS=1 CLUSTERED=1)
rts_add_shader("${RTS_SHADER_DIR}/specular.hlsl"       ps_3_0 main specularclusterednormalpacked.pso    SHADOWED=1 PACKED=1 BUMP=2 LIGHTS=1 CLUSTERED=1)
rts_add_shader("${RTS_SHADER_DIR}/specular.hlsl"       ps_3_0 main specularclusterednormalnoshadow.pso  SHADOWED=0 PACKED=0 BUMP=2 LIGHTS=1 CLUSTERED=1)
# The unlit passes also taking in the shadow receiver's work, with its soft shadow. The lit ones have no constants left for it.
rts_add_shader("${RTS_SHADER_DIR}/specular.hlsl"       ps_2_a main specularreceive.pso                  SHADOWED=1 PACKED=0 BUMP=0 RECEIVE=1)
rts_add_shader("${RTS_SHADER_DIR}/specular.hlsl"       ps_2_a main specularreceivepacked.pso            SHADOWED=1 PACKED=1 BUMP=0 RECEIVE=1)
rts_add_shader("${RTS_SHADER_DIR}/specular.hlsl"       ps_2_a main specularreceivederived.pso           SHADOWED=1 PACKED=0 BUMP=1 RECEIVE=1)
rts_add_shader("${RTS_SHADER_DIR}/specular.hlsl"       ps_2_a main specularreceivederivedpacked.pso     SHADOWED=1 PACKED=1 BUMP=1 RECEIVE=1)
rts_add_shader("${RTS_SHADER_DIR}/specular.hlsl"       ps_2_a main specularreceivenormal.pso            SHADOWED=1 PACKED=0 BUMP=2 RECEIVE=1)
rts_add_shader("${RTS_SHADER_DIR}/specular.hlsl"       ps_2_a main specularreceivenormalpacked.pso      SHADOWED=1 PACKED=1 BUMP=2 RECEIVE=1)
rts_add_shader("${RTS_SHADER_DIR}/bloomblur.hlsl"      ps_2_0 main bloomblur.pso)
rts_add_shader("${RTS_SHADER_DIR}/bloomblur.hlsl"      ps_2_0 main bloomshrink.pso              SHRINK=1)
rts_add_shader("${RTS_SHADER_DIR}/softparticle.hlsl"   ps_2_0 main softparticledepth.pso        DEPTH=1)
rts_add_shader("${RTS_SHADER_DIR}/softparticle.hlsl"   ps_2_0 main softparticleheight.pso       DEPTH=0)
# Fading and flame shading together run past ps_2_0's 64 arithmetic slots.
rts_add_shader("${RTS_SHADER_DIR}/softparticle.hlsl"   ps_2_a main softparticleflamedepth.pso   DEPTH=1 FLAME=1)
rts_add_shader("${RTS_SHADER_DIR}/softparticle.hlsl"   ps_2_a main softparticleflameheight.pso  DEPTH=0 FLAME=1)
rts_add_shader("${RTS_SHADER_DIR}/softparticle.hlsl"   ps_2_0 main particleflame.pso            SOFT=0 FLAME=1)
rts_add_shader("${RTS_SHADER_DIR}/softparticle.hlsl"   ps_2_a main particleflameterrain.pso     SOFT=0 FLAME=1 TERRAIN=1)
rts_add_shader("${RTS_SHADER_DIR}/softparticle.hlsl"   ps_2_0 main softparticleelectricdepth.pso   DEPTH=1 ELECTRIC=1)
rts_add_shader("${RTS_SHADER_DIR}/softparticle.hlsl"   ps_2_0 main softparticleelectricheight.pso  DEPTH=0 ELECTRIC=1)
rts_add_shader("${RTS_SHADER_DIR}/softparticle.hlsl"   ps_2_0 main particleelectric.pso            SOFT=0 ELECTRIC=1)
rts_add_shader("${RTS_SHADER_DIR}/softparticle.hlsl"   ps_2_a main particleelectricterrain.pso     SOFT=0 ELECTRIC=1 TERRAIN=1)
# The forked electric styles run past ps_2_0's 64 arithmetic slots.
rts_add_shader("${RTS_SHADER_DIR}/softparticle.hlsl"   ps_2_a main softparticleforkeddepth.pso          DEPTH=1 ELECTRIC=2)
rts_add_shader("${RTS_SHADER_DIR}/softparticle.hlsl"   ps_2_a main softparticleforkedheight.pso         DEPTH=0 ELECTRIC=2)
rts_add_shader("${RTS_SHADER_DIR}/softparticle.hlsl"   ps_2_a main particleforked.pso                   SOFT=0 ELECTRIC=2)
rts_add_shader("${RTS_SHADER_DIR}/softparticle.hlsl"   ps_2_a main particleforkedterrain.pso            SOFT=0 ELECTRIC=2 TERRAIN=1)
rts_add_shader("${RTS_SHADER_DIR}/softparticle.hlsl"   ps_2_a main softparticlesubtledepth.pso          DEPTH=1 ELECTRIC=3)
rts_add_shader("${RTS_SHADER_DIR}/softparticle.hlsl"   ps_2_a main softparticlesubtleheight.pso         DEPTH=0 ELECTRIC=3)
rts_add_shader("${RTS_SHADER_DIR}/softparticle.hlsl"   ps_2_a main particlesubtle.pso                   SOFT=0 ELECTRIC=3)
rts_add_shader("${RTS_SHADER_DIR}/softparticle.hlsl"   ps_2_a main particlesubtleterrain.pso            SOFT=0 ELECTRIC=3 TERRAIN=1)
rts_add_shader("${RTS_SHADER_DIR}/softparticle.hlsl"   ps_2_a main softparticlestormdepth.pso           DEPTH=1 ELECTRIC=4)
rts_add_shader("${RTS_SHADER_DIR}/softparticle.hlsl"   ps_2_a main softparticlestormheight.pso          DEPTH=0 ELECTRIC=4)
rts_add_shader("${RTS_SHADER_DIR}/softparticle.hlsl"   ps_2_a main particlestorm.pso                    SOFT=0 ELECTRIC=4)
rts_add_shader("${RTS_SHADER_DIR}/softparticle.hlsl"   ps_2_a main particlestormterrain.pso             SOFT=0 ELECTRIC=4 TERRAIN=1)
rts_add_shader("${RTS_SHADER_DIR}/softparticle.hlsl"   ps_2_0 main softparticlelaserdepth.pso      DEPTH=1 LASER=1)
rts_add_shader("${RTS_SHADER_DIR}/softparticle.hlsl"   ps_2_0 main softparticlelaserheight.pso     DEPTH=0 LASER=1)
rts_add_shader("${RTS_SHADER_DIR}/softparticle.hlsl"   ps_2_0 main particlelaser.pso               SOFT=0 LASER=1)
rts_add_shader("${RTS_SHADER_DIR}/softparticle.hlsl"   ps_2_0 main softparticlecryodepth.pso       DEPTH=1 CRYO=1)
rts_add_shader("${RTS_SHADER_DIR}/softparticle.hlsl"   ps_2_0 main softparticlecryoheight.pso      DEPTH=0 CRYO=1)
rts_add_shader("${RTS_SHADER_DIR}/softparticle.hlsl"   ps_2_0 main particlecryo.pso                SOFT=0 CRYO=1)
rts_add_shader("${RTS_SHADER_DIR}/softparticle.hlsl"   ps_2_0 main softparticlecryobeamdepth.pso   DEPTH=1 CRYO=1 BEAM=1)
rts_add_shader("${RTS_SHADER_DIR}/softparticle.hlsl"   ps_2_0 main softparticlecryobeamheight.pso  DEPTH=0 CRYO=1 BEAM=1)
rts_add_shader("${RTS_SHADER_DIR}/softparticle.hlsl"   ps_2_0 main particlecryobeam.pso            SOFT=0 CRYO=1 BEAM=1)
rts_add_shader("${RTS_SHADER_DIR}/laserglow.hlsl"      ps_2_0 main laserglow.pso)
# Overlapping glows light the ground in one pass, several beams at a time, which runs past ps_2_0's length.
rts_add_shader("${RTS_SHADER_DIR}/laserglow.hlsl"      ps_2_a main laserglow2.pso               BEAMS=2)
rts_add_shader("${RTS_SHADER_DIR}/laserglow.hlsl"      ps_2_a main laserglow4.pso               BEAMS=4)
rts_add_shader("${RTS_SHADER_DIR}/laserglow.hlsl"      ps_2_a main laserglow7.pso               BEAMS=7)
# The footprint outline and the sweep antialias with screen derivatives, which ps_2_0 lacks.
rts_add_shader("${RTS_SHADER_DIR}/animateddecal.hlsl"  ps_2_a main animateddecal.pso)
rts_add_shader("${RTS_SHADER_DIR}/footprint.hlsl"      ps_2_a main footprint.pso)
rts_add_shader("${RTS_SHADER_DIR}/footprint.hlsl"      ps_2_a main footprintring.pso            RING=1)
rts_add_shader("${RTS_SHADER_DIR}/markeroverwater.hlsl" ps_2_0 main markeroverwater.pso)
rts_add_shader("${RTS_SHADER_DIR}/heathaze.hlsl"       ps_2_0 main heathaze.pso)
# The heat smudge sizes its shift with derivatives, which ps_2_0 lacks.
rts_add_shader("${RTS_SHADER_DIR}/heatsmudge.hlsl"     ps_2_a main heatsmudge.pso)
rts_add_shader("${RTS_SHADER_DIR}/shockwave.hlsl"      ps_2_0 main shockwave.pso)
# The disruption's rings find their way across the screen with derivatives, which ps_2_0 lacks.
rts_add_shader("${RTS_SHADER_DIR}/disruption.hlsl"     ps_2_a main disruptionsprite.pso         SHAPE=0)
rts_add_shader("${RTS_SHADER_DIR}/disruption.hlsl"     ps_2_a main disruptioncenter.pso         SHAPE=1)
rts_add_shader("${RTS_SHADER_DIR}/disruption.hlsl"     ps_2_a main disruptionbeam.pso           SHAPE=2)
rts_add_shader("${RTS_SHADER_DIR}/distancefog.hlsl" ps_2_a main distancefog.pso)
rts_add_shader("${RTS_SHADER_DIR}/ambientocclusion.hlsl" ps_2_a main ambientocclusion.pso      BLUR=0)
rts_add_shader("${RTS_SHADER_DIR}/ambientocclusion.hlsl" ps_2_a main ambientocclusionblur.pso  BLUR=1)
rts_add_shader("${RTS_SHADER_DIR}/deferredlights.hlsl" vs_2_0 mainVS deferredlights.vso         VERTEX=1)
rts_add_shader("${RTS_SHADER_DIR}/deferredlights.hlsl" ps_2_a mainPS deferredlights.pso         VERTEX=0)
rts_add_shader("${RTS_SHADER_DIR}/gpulightsdebug.hlsl" vs_3_0 mainVS gpulightsdebug.vso         VERTEX=1)
rts_add_shader("${RTS_SHADER_DIR}/groundlights.hlsl"   vs_3_0 main groundlights.vso             SECOND_UV=1)
rts_add_shader("${RTS_SHADER_DIR}/groundlights.hlsl"   vs_3_0 main groundlightsroad.vso         SECOND_UV=0)
rts_add_shader("${RTS_SHADER_DIR}/gpulightsdebug.hlsl" ps_3_0 mainPS gpulightsdebug.pso         VERTEX=0)
rts_add_shader("${RTS_SHADER_DIR}/screenshadow.hlsl"   ps_2_a main screenshadow.pso             PACKED=0 CLOUD=0)
rts_add_shader("${RTS_SHADER_DIR}/screenshadow.hlsl"   ps_2_a main screenshadowcloud.pso        PACKED=0 CLOUD=1)
rts_add_shader("${RTS_SHADER_DIR}/skyclouds.hlsl"      ps_2_0 main skyclouds.pso)
rts_add_shader("${RTS_SHADER_DIR}/slopemap.hlsl"       ps_2_0 main slopemap.pso)
# The water shaders outgrow ps_2_0's instruction limit.
rts_add_shader("${RTS_SHADER_DIR}/shaderwater.hlsl"    ps_2_a main shaderwater.pso              RIVER=0 PACKED=0)
rts_add_shader("${RTS_SHADER_DIR}/shaderwater.hlsl"    ps_2_a main shaderwaterpacked.pso        RIVER=0 PACKED=1)
rts_add_shader("${RTS_SHADER_DIR}/shaderwater.hlsl"    ps_2_a main shaderriver.pso              RIVER=1 PACKED=0)
rts_add_shader("${RTS_SHADER_DIR}/shaderwater.hlsl"    ps_2_a main shaderriverpacked.pso        RIVER=1 PACKED=1)
# Vertex waves read a texture in the vertex shader, which needs shader model 3 on both ends.
rts_add_shader("${RTS_SHADER_DIR}/shaderwaterswell.hlsl" vs_3_0 main shaderwaterswell.vso)
rts_add_shader("${RTS_SHADER_DIR}/shaderwater.hlsl"    ps_3_0 main shaderwaterswell.pso         RIVER=0 SWELL=1 RICH=1 PACKED=0)
rts_add_shader("${RTS_SHADER_DIR}/shaderwater.hlsl"    ps_3_0 main shaderwaterswellpacked.pso   RIVER=0 SWELL=1 RICH=1 PACKED=1)
rts_add_shader("${RTS_SHADER_DIR}/shaderwaterswell.hlsl" vs_3_0 main shaderwaterradial.vso RADIAL=1)
rts_add_shader("${RTS_SHADER_DIR}/shaderwater.hlsl"    ps_3_0 main shaderwaterradial.pso        RIVER=0 SWELL=1 RADIAL=1 RICH=1 PACKED=0)
rts_add_shader("${RTS_SHADER_DIR}/shaderwater.hlsl"    ps_3_0 main shaderwaterradialpacked.pso  RIVER=0 SWELL=1 RADIAL=1 RICH=1 PACKED=1)
# Flat water and rivers in shader model 3, for the layered waves and sparkles.
rts_add_shader("${RTS_SHADER_DIR}/shaderwaterswell.hlsl" vs_3_0 main shaderwaterflat.vso FLAT=1)
rts_add_shader("${RTS_SHADER_DIR}/shaderwater.hlsl"    ps_3_0 main shaderwaterrich.pso          RIVER=0 RICH=1 PACKED=0)
rts_add_shader("${RTS_SHADER_DIR}/shaderwater.hlsl"    ps_3_0 main shaderwaterrichpacked.pso    RIVER=0 RICH=1 PACKED=1)
rts_add_shader("${RTS_SHADER_DIR}/shaderwater.hlsl"    ps_3_0 main shaderriverrich.pso          RIVER=1 RICH=1 PACKED=0)
rts_add_shader("${RTS_SHADER_DIR}/shaderwater.hlsl"    ps_3_0 main shaderriverrichpacked.pso    RIVER=1 RICH=1 PACKED=1)
# The storm walks a view ray in a loop and reads textures per vertex, which both need shader model 3.
rts_add_shader("${RTS_SHADER_DIR}/storm.hlsl"          vs_3_0 mainVS stormhaze.vso              GRAIN=0)
rts_add_shader("${RTS_SHADER_DIR}/storm.hlsl"          ps_3_0 mainPS stormhaze.pso              GRAIN=0)
rts_add_shader("${RTS_SHADER_DIR}/storm.hlsl"          vs_3_0 mainVS stormgrain.vso             GRAIN=1)
rts_add_shader("${RTS_SHADER_DIR}/storm.hlsl"          ps_3_0 mainPS stormgrain.pso             GRAIN=1)
# The grade runs past ps_2_0's 64 arithmetic slots.
rts_add_shader("${RTS_SHADER_DIR}/colorlut.hlsl"       ps_2_a main colorlut.pso                 LUT=1)
rts_add_shader("${RTS_SHADER_DIR}/colorlut.hlsl"       ps_2_a main colorgrade.pso               LUT=0)
rts_add_shader("${RTS_SHADER_DIR}/uiimage.hlsl"        vs_2_0 mainVS uiimage.vso)
rts_add_shader("${RTS_SHADER_DIR}/uiimage.hlsl"        ps_2_0 mainPS uiimage.pso                GRAY=0)
rts_add_shader("${RTS_SHADER_DIR}/uiimage.hlsl"        ps_2_0 mainPS uiimagegray.pso            GRAY=1)
# The fluid field outgrows ps_2_0, and the surface reads its textures with tex2Dlod, which needs shader model 3.
rts_add_shader("${RTS_SHADER_DIR}/fluid.hlsl"          ps_2_a main fluidfield.pso               PASS=0)
rts_add_shader("${RTS_SHADER_DIR}/fluid.hlsl"          vs_3_0 mainVS fluidsurface.vso           PASS=1)
rts_add_shader("${RTS_SHADER_DIR}/fluid.hlsl"          ps_3_0 mainPS fluidsurface.pso           PASS=1)
# Headlights read the scene's depth with tex2Dlod, which needs shader model 3.
rts_add_shader("${RTS_SHADER_DIR}/headlight.hlsl"      vs_3_0 mainVS headlightbeam.vso          POOL=0)
rts_add_shader("${RTS_SHADER_DIR}/headlight.hlsl"      ps_3_0 mainPS headlightbeam.pso          POOL=0)
rts_add_shader("${RTS_SHADER_DIR}/headlight.hlsl"      vs_3_0 mainVS headlightpool.vso          POOL=1)
rts_add_shader("${RTS_SHADER_DIR}/headlight.hlsl"      ps_3_0 mainPS headlightpool.pso          POOL=1)
rts_add_shader("${RTS_SHADER_DIR}/headlight.hlsl"      ps_3_0 mainPS headlightpoolmax.pso       POOL=2)
# The mirrors read the skybox, which runs past ps_2_0's 64 arithmetic slots.
rts_add_shader("${RTS_SHADER_DIR}/planarmirror.hlsl"   ps_2_a main planarmirror.pso             REFRACT=0)
rts_add_shader("${RTS_SHADER_DIR}/planarmirror.hlsl"   ps_2_a main planarmirrorrefract.pso      REFRACT=1)
rts_add_shader("${RTS_SHADER_DIR}/planarmirror.hlsl"   ps_2_a main planarmirrorglass.pso        REFRACT=1 GLASS=1)
rts_add_shader("${RTS_SHADER_DIR}/tornado.hlsl"        vs_2_0 mainVS tornado.vso)
rts_add_shader("${RTS_SHADER_DIR}/tornado.hlsl"        ps_2_0 mainPS tornado.pso)
# The cyclone marches through its ball in a loop, which needs shader model 3.
rts_add_shader("${RTS_SHADER_DIR}/cyclone.hlsl"        vs_3_0 mainVS cyclone.vso)
rts_add_shader("${RTS_SHADER_DIR}/cyclone.hlsl"        ps_3_0 mainPS cyclone.pso)
# SMAA searches along edges in loops, which need shader model 3.
set(RTS_SMAA_PASS 0)
foreach(name smaaedges smaaweights smaablend)
    rts_add_shader("${RTS_SHADER_DIR}/smaa.hlsl"       vs_3_0 mainVS ${name}.vso                  PASS=${RTS_SMAA_PASS})
    rts_add_shader("${RTS_SHADER_DIR}/smaa.hlsl"       ps_3_0 mainPS ${name}.pso                  PASS=${RTS_SMAA_PASS})
    # The library is a dependency of these alone, so changing it leaves the other shaders built.
    foreach(output ${name}.vso ${name}.pso)
        add_custom_command(OUTPUT "${RTS_SHADER_OUTPUT_DIR}/${output}" DEPENDS "${CMAKE_SOURCE_DIR}/${RTS_SHADER_DIR}/smaalib.hlsli" APPEND)
    endforeach()
    math(EXPR RTS_SMAA_PASS "${RTS_SMAA_PASS} + 1")
endforeach()

# The tree and classic water shaders are checked in already assembled, so they embed as they are.
set(RTS_PREBUILT_SHADER_DIR "${CMAKE_SOURCE_DIR}/GeneralsMD/Code/GameEngineDevice/Source/W3DDevice/GameClient/Shaders")
set(RTS_PREBUILT_SHADERS
    "${RTS_PREBUILT_SHADER_DIR}/Trees.vso"
    "${RTS_PREBUILT_SHADER_DIR}/water.pso"
    "${RTS_PREBUILT_SHADER_DIR}/riverwater.pso"
    "${RTS_PREBUILT_SHADER_DIR}/trapezoidwater.pso"
)

# The list file changes only when a shader is added or dropped, which the table must follow too.
set(RTS_EMBEDDED_SHADERS_LIST "${CMAKE_BINARY_DIR}/generated/EmbeddedShaders.txt")
string(JOIN "\n" RTS_EMBEDDED_SHADERS_LIST_CONTENT ${RTS_SHADER_OUTPUTS} ${RTS_PREBUILT_SHADERS})
file(CONFIGURE OUTPUT "${RTS_EMBEDDED_SHADERS_LIST}" CONTENT "${RTS_EMBEDDED_SHADERS_LIST_CONTENT}\n" @ONLY)

add_custom_command(
    OUTPUT "${RTS_EMBEDDED_SHADERS_SOURCE}"
    COMMAND "${CMAKE_COMMAND}"
        "-DLIST_FILE=${RTS_EMBEDDED_SHADERS_LIST}"
        "-DOUTPUT_FILE=${RTS_EMBEDDED_SHADERS_SOURCE}"
        -P "${CMAKE_SOURCE_DIR}/cmake/embed_shaders.cmake"
    DEPENDS ${RTS_SHADER_OUTPUTS} ${RTS_PREBUILT_SHADERS} "${RTS_EMBEDDED_SHADERS_LIST}" "${CMAKE_SOURCE_DIR}/cmake/embed_shaders.cmake"
    COMMENT "Embedding the compiled shaders"
    VERBATIM
)

add_custom_target(rts_shaders ALL DEPENDS ${RTS_SHADER_OUTPUTS} "${RTS_EMBEDDED_SHADERS_SOURCE}")
