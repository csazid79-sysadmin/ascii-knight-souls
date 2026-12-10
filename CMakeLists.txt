cmake_minimum_required(VERSION 3.16)
project(ascii_knight_souls CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Find or fetch Raylib
find_package(raylib QUIET)
if (NOT raylib_FOUND)
    include(FetchContent)
    set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(
        raylib
        GIT_REPOSITORY https://github.com/raysan5/raylib.git
        GIT_TAG 5.5
    )
    FetchContent_MakeAvailable(raylib)
endif()

add_executable(ascii_knight_souls
    src/main.cpp
    src/combat.cpp
    src/world.cpp
    src/steam_net.cpp
)

target_include_directories(ascii_knight_souls PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/steamworks/include
)

target_link_libraries(ascii_knight_souls PRIVATE raylib)

if (WIN32)
    target_link_libraries(ascii_knight_souls PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/steamworks/lib/steam_api64.lib
    )
    # Copy steam_api64.dll and steam_appid.txt next to the executable
    add_custom_command(TARGET ascii_knight_souls POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/third_party/steamworks/lib/steam_api64.dll"
            "$<TARGET_FILE_DIR:ascii_knight_souls>/steam_api64.dll"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/steam_appid.txt"
            "$<TARGET_FILE_DIR:ascii_knight_souls>/steam_appid.txt"
    )
endif()
