cmake_minimum_required(VERSION 3.21)
project(ht2_vulkan_road LANGUAGES CXX)
if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "The DXVK bridge uses the Windows x86 game ABI")
endif()
find_program(DXC_EXECUTABLE NAMES dxc REQUIRED)
find_path(VULKAN_HEADERS vulkan/vulkan.h HINTS "$ENV{VULKAN_SDK}/Include" REQUIRED)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
option(HT2_VK_AUDIT_SHADOW_MAPS "Encode exact and mapped lamp visibility in the same frame" OFF)
if(HT2_VK_AUDIT_SHADOW_MAPS)
    set(shadow_audit_define -DHT2_VK_AUDIT_SHADOW_MAPS=1)
endif()
foreach(stage IN ITEMS vs ps shadowVs colors baseVs basePs)
    set(profile vs_6_0)
    if(stage STREQUAL "ps" OR stage STREQUAL "basePs")
        set(profile ps_6_0)
    endif()
    set(source road.hlsl)
    if(stage STREQUAL "colors")
        set(profile cs_6_0)
        set(source colors.hlsl)
    endif()
    add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/${stage}.spv"
        COMMAND "${DXC_EXECUTABLE}" -spirv ${shadow_audit_define} -fvk-use-dx-layout -T "${profile}" -E "${stage}"
                -Fo "${CMAKE_CURRENT_BINARY_DIR}/${stage}.spv" "${CMAKE_CURRENT_SOURCE_DIR}/${source}"
        DEPENDS ${source} optics.hlsli VERBATIM)
endforeach()
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/shaders.inc"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/embed_shaders.py"
            "${CMAKE_CURRENT_BINARY_DIR}"
    DEPENDS baseVs.spv basePs.spv vs.spv ps.spv shadowVs.spv colors.spv embed_shaders.py VERBATIM)
add_library(ht2-road-vulkan SHARED road_pass.cpp "${CMAKE_CURRENT_BINARY_DIR}/shaders.inc")
target_include_directories(ht2-road-vulkan PRIVATE "../../src/common" "${VULKAN_HEADERS}" "${CMAKE_CURRENT_BINARY_DIR}")
target_compile_features(ht2-road-vulkan PRIVATE cxx_std_17)
target_compile_definitions(ht2-road-vulkan PRIVATE _CRT_SECURE_NO_WARNINGS)


if(HT2_VK_AUDIT_SHADOW_MAPS)
    target_compile_definitions(ht2-road-vulkan PRIVATE HT2_VK_AUDIT_SHADOW_MAPS=1)
endif()
