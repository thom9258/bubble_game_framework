cmake_minimum_required(VERSION 3.25)

project(bubble VERSION 0.1.0)

if(UNIX AND NOT APPLE)
    set(CMAKE_CXX_FLAGS "-ggdb -pg")
elseif(MSVC)
    set(CMAKE_CXX_FLAGS "/EHsc")
endif()

set(CMAKE_CXX_STANDARD 23)
set(CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_program(GLSLC_EXECUTABLE glslc REQUIRED)
find_package(Python3 REQUIRED COMPONENTS Interpreter)

find_package(Vulkan REQUIRED)
find_package(SDL2 REQUIRED)

include(FetchContent)
message(STATUS "Fetching glm")
FetchContent_Declare(glm
  GIT_REPOSITORY https://github.com/g-truc/glm.git
  GIT_TAG        1.0.1
  GIT_SHALLOW    TRUE
  SYSTEM
)

message(STATUS "Fetching ImGUI")
FetchContent_Declare(imgui_external
  GIT_REPOSITORY https://github.com/ocornut/imgui.git
  GIT_TAG v1.92.8
  GIT_SHALLOW TRUE
  SYSTEM
)

message(STATUS "Fetching cgltf")
FetchContent_Declare(cgltf
  GIT_REPOSITORY https://github.com/jkuhlmann/cgltf.git
  GIT_TAG        v1.14
  GIT_SHALLOW    TRUE
  SYSTEM
)

message(STATUS "Fetching stb")
FetchContent_Declare(stb
  GIT_REPOSITORY https://github.com/nothings/stb.git
  GIT_TAG        033efa1bcb750136ac98e997d53833b758e0089b
  # no GIT_SHALLOW: shallow clones can't check out a pinned commit hash
  SYSTEM
)

FetchContent_MakeAvailable(glm cgltf stb imgui_external)

add_library(imgui
  ${imgui_external_SOURCE_DIR}/imgui.cpp
  ${imgui_external_SOURCE_DIR}/imgui_draw.cpp
  ${imgui_external_SOURCE_DIR}/imgui_tables.cpp
  ${imgui_external_SOURCE_DIR}/imgui_widgets.cpp
  ${imgui_external_SOURCE_DIR}/backends/imgui_impl_sdl2.cpp
  ${imgui_external_SOURCE_DIR}/backends/imgui_impl_vulkan.cpp
)

target_include_directories(imgui SYSTEM
PUBLIC
   ${imgui_external_SOURCE_DIR}
   ${SDL2_INCLUDE_DIRS}
)

set(SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/source/bubble.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/source/context.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/source/texture_pipeline.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/source/renderer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/source/camera.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/source/timer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/source/resources.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/source/direct_buffer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/source/gpu_buffer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/source/texture.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/source/bitmap.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/source/task_graph.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/source/uniform_arena.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/source/input.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/source/animation.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/source/stb.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/source/model.cpp
)

add_library(${PROJECT_NAME} ${SOURCES})

target_compile_features(${PROJECT_NAME} PUBLIC cxx_std_23)

option(BUBBLE_WARNINGS_AS_ERRORS "Treat warnings as errors" ON)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(${PROJECT_NAME} PRIVATE
        -Wall -Wextra -Wpedantic
        -Wshadow
        -Wconversion -Wsign-conversion
        -Wdouble-promotion
        -Wold-style-cast
        -Wcast-align
        -Wcast-qual
        -Wnon-virtual-dtor
        -Woverloaded-virtual
        -Wnull-dereference
        -Wimplicit-fallthrough
        -Wformat=2
        -Wmissing-declarations
        -Wundef
        -Werror=return-type
    )
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_compile_options(${PROJECT_NAME} PRIVATE
            -Wduplicated-cond
            -Wduplicated-branches
            -Wlogical-op
            -Wuseless-cast
        )
    endif()
    if(BUBBLE_WARNINGS_AS_ERRORS)
        target_compile_options(${PROJECT_NAME} PRIVATE -Werror)
    endif()
elseif(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /W4 /permissive-
        $<$<BOOL:${BUBBLE_WARNINGS_AS_ERRORS}>:/WX>)
endif()

set(COMPILE_AND_EMBED_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/shaders/compile_and_embed.py")
set(SHADER_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/shaders")
file(GLOB SHADER_SHARED_FILES CONFIGURE_DEPENDS "${SHADER_INCLUDE_DIR}/*.shared")
file(GLOB SHADER_UTILITY_FILES CONFIGURE_DEPENDS "${SHADER_INCLUDE_DIR}/*.utility")
set(SHADER_DEFS_FILE "${CMAKE_CURRENT_SOURCE_DIR}/source/cdefs.h")
set(GENERATED_SHADERS_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated/embedded_shaders")
file(MAKE_DIRECTORY ${GENERATED_SHADERS_DIR})

function(compile_and_embed_shader SHADER_FILENAME VAR_NAME OUTPUT_HEADER_NAME)
    set(SHADER_PATH "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${SHADER_FILENAME}")
    set(HEADER_FILE "${GENERATED_SHADERS_DIR}/${OUTPUT_HEADER_NAME}")
    
    add_custom_command(
        OUTPUT 
            ${HEADER_FILE}
        COMMAND 
            Python3::Interpreter ${COMPILE_AND_EMBED_SCRIPT} 
            ${GLSLC_EXECUTABLE} ${SHADER_PATH} ${HEADER_FILE} ${VAR_NAME} ${SHADER_INCLUDE_DIR}
        DEPENDS 
            ${SHADER_PATH}
            ${COMPILE_AND_EMBED_SCRIPT}
            ${SHADER_SHARED_FILES}
            ${SHADER_UTILITY_FILES}
            ${SHADER_DEFS_FILE}
        COMMENT 
            "Compiles and bakes GLSL '${SHADER_FILENAME}'"
        VERBATIM
    )

    set_source_files_properties(${HEADER_FILE} PROPERTIES GENERATED TRUE)
    target_sources(${PROJECT_NAME} PRIVATE ${HEADER_FILE})
endfunction()

compile_and_embed_shader("flatcolor.vert" "flatcolor_vert" "flatcolor_vert.hpp")
compile_and_embed_shader("flatcolor.frag" "flatcolor_frag" "flatcolor_frag.hpp")
compile_and_embed_shader("texture.vert" "texture_vert" "texture_vert.hpp")
compile_and_embed_shader("texture.frag" "texture_frag" "texture_frag.hpp")
compile_and_embed_shader("texture_cutout.frag" "texture_cutout_frag" "texture_cutout_frag.hpp")
compile_and_embed_shader("texture_blended.frag" "texture_blended_frag" "texture_blended_frag.hpp")
compile_and_embed_shader("animation.vert" "animation_vert" "animation_vert.hpp")
compile_and_embed_shader("animation.frag" "animation_frag" "animation_frag.hpp")

target_include_directories(${PROJECT_NAME} 
PUBLIC 
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/include/internal
PRIVATE
    ${CMAKE_CURRENT_BINARY_DIR}/generated
)

target_include_directories(${PROJECT_NAME} SYSTEM
PRIVATE
    ${cgltf_SOURCE_DIR}
    ${stb_SOURCE_DIR}
)

target_link_libraries(${PROJECT_NAME} 
    PUBLIC
    SDL2::SDL2
    Vulkan::Vulkan
    glm::glm
    imgui
)

