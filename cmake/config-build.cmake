# Do we want to build extra SDK stuff or just the game binary?
option(RTS_BUILD_CORE_TOOLS "Build core tools" ON)
option(RTS_BUILD_CORE_EXTRAS "Build core extra tools/tests" OFF)
option(RTS_BUILD_ZEROHOUR "Build Zero Hour code." ON)
option(RTS_BUILD_GENERALS "Build Generals code." ON)
option(RTS_BUILD_OPTION_PROFILE "Build code with the \"Profile\" configuration." OFF)
option(RTS_BUILD_OPTION_PROFILE_TRACY "Build code with Tracy profiling enabled." OFF)
option(RTS_BUILD_OPTION_DEBUG "Build code with the \"Debug\" configuration." OFF)
option(RTS_BUILD_OPTION_ASAN "Build code with Address Sanitizer." OFF)
option(RTS_BUILD_OPTION_VC6_FULL_DEBUG "Build VC6 with full debug info." OFF)
option(RTS_BUILD_GENERALS_ONLINE "Build the Generals Online services stack for Zero Hour (replaces GameSpy online when ON)" OFF)
option(RTS_GENERALS_ONLINE_60HZ "Run the Generals Online simulation at 60 Hz like the official client; OFF runs the classic 30 Hz" ON)
option(RTS_GENERALS_ONLINE_DETERMINISTIC_MATH "Use GameMath in the Generals Online build, for a client that must match other operating systems; OFF uses the CPU's float math" OFF)

set(RTS_D3D_BACKEND "D3D8" CACHE STRING "Direct3D backend to render with.")
set_property(CACHE RTS_D3D_BACKEND PROPERTY STRINGS "D3D8" "D3D9")

# Experimental: build WorldBuilder (Zero Hour) with an embedded Qt event loop that
# coexists with MFC (Phase 1 of an incremental MFC -> Qt migration). OFF leaves the
# normal MFC build completely unchanged. Requires a Qt5 of the same architecture (-DCMAKE_PREFIX_PATH).
option(RTS_ENABLE_WORLDBUILDER_QT "Build WorldBuilder with an embedded Qt event loop (experimental Phase 1 Qt migration)." OFF)
option(RTS_BUILD_OPTION_GAME_MCP "Build the game with the MCP bridge that tools can drive it through (-mcp)." ON)
option(RTS_BUILD_OPTION_VOICE_CHAT "Build peer to peer voice chat for LAN and online games (fetches Opus)." ON)

if(NOT RTS_BUILD_ZEROHOUR AND NOT RTS_BUILD_GENERALS)
    set(RTS_BUILD_ZEROHOUR TRUE)
    message("You must select one project to build, building Zero Hour by default.")
endif()

add_feature_info(CoreTools RTS_BUILD_CORE_TOOLS "Build Core Mod Tools")
add_feature_info(CoreExtras RTS_BUILD_CORE_EXTRAS "Build Core Extra Tools/Tests")
add_feature_info(ZeroHourStuff RTS_BUILD_ZEROHOUR "Build Zero Hour code")
add_feature_info(GeneralsStuff RTS_BUILD_GENERALS "Build Generals code")
add_feature_info(ProfileBuild RTS_BUILD_OPTION_PROFILE "Building as a \"Profile\" build")
add_feature_info(DebugBuild RTS_BUILD_OPTION_DEBUG "Building as a \"Debug\" build")
add_feature_info(AddressSanitizer RTS_BUILD_OPTION_ASAN "Building with address sanitizer")
if(RTS_BUILD_GENERALS_ONLINE)
    # Declared before GenOnline's hook, which would otherwise default the DSN to its crash report server.
    set(GENONLINE_SENTRY_DSN "" CACHE STRING "Crash report DSN of release builds, a DSN enables crash reports")
    option(GENONLINE_FORK_VCRUNTIME_CHECK "Build GenOnline's VC++ runtime check, which can download and run the redistributable" OFF)
    include(${CMAKE_SOURCE_DIR}/GenOnline/cmake/config-build.cmake)
    if(RTS_GENERALS_ONLINE_DETERMINISTIC_MATH)
        add_compile_definitions(USE_DETERMINISTIC_MATH=1)
    endif()
elseif(RTS_BUILD_64BIT)
    set(RTS_SOURCE_URL "https://github.com/triatomic/contraZH" CACHE STRING "Public repository of this source that the audio library notice names as the source of the build.")
    list(APPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/GenOnline/cmake")
    include(${CMAKE_SOURCE_DIR}/GenOnline/cmake/config-build.cmake)
    # The OpenAL backend locks a std::mutex, which crashes on a msvcp140.dll older than VS 2022 17.10 without this.
    add_compile_definitions(_DISABLE_CONSTEXPR_MUTEX_CONSTRUCTOR)
endif()
add_feature_info(WorldBuilderQt RTS_ENABLE_WORLDBUILDER_QT "Building WorldBuilder with an embedded Qt event loop (experimental)")
add_feature_info(Vc6FullDebug RTS_BUILD_OPTION_VC6_FULL_DEBUG "Building VC6 with full debug info")
add_feature_info(FFmpegSupport RTS_BUILD_OPTION_FFMPEG "Building with FFmpeg support")
add_feature_info(GeneralsOnline RTS_BUILD_GENERALS_ONLINE "Building the Generals Online network stack")
add_feature_info(GeneralsOnline60Hz RTS_GENERALS_ONLINE_60HZ "Running the Generals Online simulation at 60 Hz")
add_feature_info(GeneralsOnlineDeterministicMath RTS_GENERALS_ONLINE_DETERMINISTIC_MATH "Using GameMath in the Generals Online build")
add_feature_info(GameMcp RTS_BUILD_OPTION_GAME_MCP "Building the game with the MCP bridge")
add_feature_info(VoiceChat RTS_BUILD_OPTION_VOICE_CHAT "Building peer to peer voice chat")

set(RTS_BUILD_OUTPUT_SUFFIX "" CACHE STRING "Suffix appended to output names of installable targets")

if(RTS_BUILD_ZEROHOUR)
    option(RTS_BUILD_ZEROHOUR_TOOLS "Build tools for Zero Hour" ON)
    option(RTS_BUILD_ZEROHOUR_EXTRAS "Build extra tools/tests for Zero Hour" OFF)
    option(RTS_BUILD_ZEROHOUR_DOCS "Build documentation for Zero Hour" OFF)

    add_feature_info(ZeroHourTools RTS_BUILD_ZEROHOUR_TOOLS "Build Zero Hour Mod Tools")
    add_feature_info(ZeroHourExtras RTS_BUILD_ZEROHOUR_EXTRAS "Build Zero Hour Extra Tools/Tests")
    add_feature_info(ZeroHourDocs RTS_BUILD_ZEROHOUR_DOCS "Build Zero Hour Documentation")
endif()

if(RTS_BUILD_GENERALS)
    option(RTS_BUILD_GENERALS_TOOLS "Build tools for Generals" ON)
    option(RTS_BUILD_GENERALS_EXTRAS "Build extra tools/tests for Generals" OFF)
    option(RTS_BUILD_GENERALS_DOCS "Build documentation for Generals" OFF)

    add_feature_info(GeneralsTools RTS_BUILD_GENERALS_TOOLS "Build Generals Mod Tools")
    add_feature_info(GeneralsExtras RTS_BUILD_GENERALS_EXTRAS "Build Generals Extra Tools/Tests")
    add_feature_info(GeneralsDocs RTS_BUILD_GENERALS_DOCS "Build Generals Documentation")
endif()


if(NOT IS_VS6_BUILD)
    # Because we set CMAKE_CXX_STANDARD_REQUIRED and CMAKE_CXX_EXTENSIONS in the compilers.cmake this should be enforced.
    target_compile_features(deps_config INTERFACE cxx_std_20)
endif()

if(IS_VS6_BUILD AND RTS_BUILD_OPTION_VC6_FULL_DEBUG)
    target_compile_options(deps_config INTERFACE ${RTS_FLAGS} /Zi)
else()
    target_compile_options(deps_config INTERFACE ${RTS_FLAGS})
endif()

if(UNIX)
    target_compile_definitions(deps_config INTERFACE _UNIX)
endif()


# This disables a lot of warnings steering developers to use windows only functions/function names.
if(MSVC)
    target_compile_definitions(core_config INTERFACE _CRT_NONSTDC_NO_WARNINGS _CRT_SECURE_NO_WARNINGS $<$<CONFIG:DEBUG>:_DEBUG_CRT>)
endif()

if(RTS_BUILD_OPTION_DEBUG)
    target_compile_definitions(core_config INTERFACE RTS_DEBUG WWDEBUG DEBUG)
else()
    target_compile_definitions(core_config INTERFACE RTS_RELEASE NDEBUG)
endif()

if(RTS_BUILD_OPTION_PROFILE)
    target_compile_definitions(core_config INTERFACE RTS_PROFILE_LEGACY)
endif()

if(RTS_BUILD_OPTION_GAME_MCP)
    target_compile_definitions(core_config INTERFACE RTS_GAME_MCP)
endif()

if(RTS_BUILD_OPTION_VOICE_CHAT)
    target_compile_definitions(core_config INTERFACE RTS_VOICE_CHAT)
endif()
