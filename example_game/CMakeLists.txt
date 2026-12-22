cmake_minimum_required(VERSION 3.2)

add_subdirectory(
    ${CMAKE_CURRENT_SOURCE_DIR}/../
    ${CMAKE_CURRENT_BINARY_DIR}/bubble_game_framework)

project(game VERSION 0.1.0)

set(CMAKE_CXX_FLAGS "-ggdb -pg")
set(CMAKE_CXX_STANDARD 23)
set(CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_executable(${PROJECT_NAME} main.cpp)

target_compile_options(${PROJECT_NAME} PRIVATE
    -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion
    -Werror=return-type -Werror
)

target_link_libraries(${PROJECT_NAME} 
    bubble
)
