cmake_minimum_required(VERSION 3.15)
project(IniNameRegistryTests LANGUAGES CXX)

add_executable(ini_name_registry_test IniNameRegistryTest.cpp)
target_include_directories(ini_name_registry_test PRIVATE ../GeneralsMD/Code/GameEngine/Include)
target_compile_definitions(ini_name_registry_test PRIVATE _CRT_SECURE_NO_WARNINGS)

enable_testing()
add_test(NAME ini_name_registry COMMAND ini_name_registry_test)

add_executable(damage_fx_entry_test DamageFXEntryTest.cpp)
target_include_directories(damage_fx_entry_test PRIVATE ../Core/GameEngine/Include)
add_test(NAME damage_fx_entry COMMAND damage_fx_entry_test)

add_executable(tread_arm_test TreadArmTest.cpp)
target_include_directories(tread_arm_test PRIVATE ../Core/GameEngineDevice/Include)
add_test(NAME tread_arm COMMAND tread_arm_test)

add_executable(countdown_step_test CountdownStepTest.cpp)
target_include_directories(countdown_step_test PRIVATE ../GeneralsMD/Code/GameEngine/Include)
add_test(NAME countdown_step COMMAND countdown_step_test)

add_executable(segment_entry_test SegmentEntryTest.cpp)
target_include_directories(segment_entry_test PRIVATE ../GeneralsMD/Code/GameEngine/Include)
add_test(NAME segment_entry COMMAND segment_entry_test)

add_executable(production_progress_test ProductionProgressTest.cpp)
target_include_directories(production_progress_test PRIVATE ../GeneralsMD/Code/GameEngine/Include)
add_test(NAME production_progress COMMAND production_progress_test)

# Only a 64-bit build maps archives.
if(MSVC AND CMAKE_SIZEOF_VOID_P EQUAL 8)
    add_executable(archive_mapping_test
        ArchiveMapping/ArchiveMappingTest.cpp
        ../Core/GameEngine/Source/Common/System/ArchiveMapping.cpp)
    target_compile_features(archive_mapping_test PRIVATE cxx_std_20)
    target_include_directories(archive_mapping_test PRIVATE ArchiveMapping ../Core/GameEngine/Include)
    target_compile_definitions(archive_mapping_test PRIVATE _CRT_SECURE_NO_WARNINGS)
    add_test(NAME archive_mapping COMMAND archive_mapping_test)
endif()

# Needs the libraries of the main build.
if(TARGET z_ww3d2)
    add_executable(dds_file_test
        DdsFileTest.cpp
        ../GeneralsMD/Code/Libraries/Source/WWVegas/WW3D2/ddsfile.cpp)
    target_include_directories(dds_file_test PRIVATE
        ../GeneralsMD/Code/Libraries/Source/WWVegas/WW3D2
        ../Core/Libraries/Source/WWVegas/WW3D2)
    target_precompile_headers(dds_file_test PRIVATE
        [["Precompiled/BasePrecomp.h"]] # Must be first
        [["dx8wrapper.h"]])
    target_link_libraries(dds_file_test PRIVATE core_wwdebug core_wwlib core_wwmath core_wwstub z_wwcommon zi_always)
    add_test(NAME dds_file COMMAND dds_file_test)

    add_executable(foliage_flex_test
        FoliageFlexTest.cpp
        ../Core/Libraries/Source/WWVegas/WW3D2/foliageflex.cpp)
    target_include_directories(foliage_flex_test PRIVATE ../Core/Libraries/Source/WWVegas/WW3D2)
    target_link_libraries(foliage_flex_test PRIVATE core_wwdebug core_wwlib core_wwmath z_wwcommon zi_always)
    add_test(NAME foliage_flex COMMAND foliage_flex_test)
endif()
