cmake_minimum_required(VERSION 3.21)

cmake_path(GET CMAKE_CURRENT_SOURCE_DIR PARENT_PATH repo_root)
file(STRINGS "${repo_root}/VERSION" VERSION LIMIT_COUNT 1)
file(STRINGS "${repo_root}/app.env" app_env REGEX "^[A-Z_]+=")
foreach(line IN LISTS app_env)
    string(REGEX MATCH "^([A-Z_]+)=(.*)$" match "${line}")
    set(${CMAKE_MATCH_1} "${CMAKE_MATCH_2}")
endforeach()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${repo_root}/VERSION" "${repo_root}/app.env")

project(${APP_NAME} VERSION ${VERSION} LANGUAGES CXX)
if(WIN32)
    enable_language(RC)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.10 REQUIRED COMPONENTS Widgets)

set(MPV_INCLUDE_DIR "" CACHE PATH "Folder holding mpv/client.h")
set(MPV_LIBRARY "" CACHE FILEPATH "libmpv.dll.a for Windows, libmpv.dylib for the native build")

option(BUILD_TESTING "Build the QtTest programs" ON)

add_subdirectory(core)
add_subdirectory(app)
if(BUILD_TESTING)
    enable_testing()
    add_subdirectory(tests)
endif()
