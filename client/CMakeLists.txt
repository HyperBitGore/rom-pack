cmake_minimum_required(VERSION 3.25)

project(rom_pack_client LANGUAGES CXX)

include(FetchContent)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)
pkg_check_modules(SDL2_IMAGE REQUIRED IMPORTED_TARGET SDL2_image)

set(BUILD_CURL_EXE OFF CACHE BOOL "" FORCE)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(CURL_USE_LIBPSL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    curl
    GIT_REPOSITORY https://github.com/curl/curl.git
    GIT_TAG curl-8_23_0
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(curl)

FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.11.3
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(nlohmann_json)

FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.91.9b
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(imgui)

FetchContent_Declare(
    portable_file_dialogs
    GIT_REPOSITORY https://github.com/samhocevar/portable-file-dialogs.git
    GIT_TAG c12ea8c9a727f5320a2b4570aee863bbede2a204
    GIT_SHALLOW TRUE
)
FetchContent_Populate(portable_file_dialogs)
add_library(portable_file_dialogs INTERFACE)
target_include_directories(portable_file_dialogs INTERFACE
    ${portable_file_dialogs_SOURCE_DIR}
)

find_package(OpenGL REQUIRED)
find_package(Threads REQUIRED)

add_library(imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_demo.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl2.cpp
)

target_include_directories(imgui PUBLIC
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
)

target_link_libraries(imgui PUBLIC
    PkgConfig::SDL2
    OpenGL::GL
)

add_executable(client ${CMAKE_CURRENT_SOURCE_DIR}/client.cpp
    request.hpp
    request.cpp
    pages.hpp
    pages.cpp
    cover.cpp
    current_page.hpp
    current_page.cpp
    database.hpp
    database.cpp
    elements/item.hpp
    elements/elements.hpp
    elements/elements.cpp
    elements/collision.hpp
    elements/button.hpp
    elements/button.cpp
)
target_link_libraries(client PRIVATE
    Threads::Threads
    imgui
    PkgConfig::SDL2_IMAGE
    CURL::libcurl
    nlohmann_json::nlohmann_json
    portable_file_dialogs
)

add_executable(loading_test EXCLUDE_FROM_ALL tests/loading_test.cpp database.cpp)
target_include_directories(loading_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(loading_test PRIVATE Threads::Threads)
