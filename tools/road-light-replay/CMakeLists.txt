cmake_minimum_required(VERSION 3.21)
project(ht2_road_light_replay LANGUAGES CXX)

find_package(SDL3 3.2 REQUIRED CONFIG)
find_program(DXC_EXECUTABLE NAMES dxc REQUIRED)
add_executable(road-light-replay replay.cpp)
target_compile_features(road-light-replay PRIVATE cxx_std_11)
target_link_libraries(road-light-replay PRIVATE SDL3::SDL3)
set(shader_objects)
foreach(stage IN ITEMS vs ps)
    set(output "${CMAKE_CURRENT_BINARY_DIR}/${stage}.spv")
    add_custom_command(OUTPUT "${output}"
        COMMAND "${DXC_EXECUTABLE}" -spirv -T "${stage}_6_0" -E "${stage}" -Fo "${output}"
                "${CMAKE_CURRENT_SOURCE_DIR}/road.hlsl"
        DEPENDS road.hlsl VERBATIM)
    list(APPEND shader_objects "${output}")
endforeach()
add_custom_target(road-shaders DEPENDS ${shader_objects})
add_dependencies(road-light-replay road-shaders)
if(WIN32)
    add_custom_command(TARGET road-light-replay POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:SDL3::SDL3>"
                "$<TARGET_FILE_DIR:road-light-replay>" VERBATIM)
endif()
