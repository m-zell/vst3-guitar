cmake_minimum_required(VERSION 3.22)

# Must be set before project(): one plugin for Apple and Intel processors, and the oldest macOS iPlug2 supports
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET "13.0" CACHE STRING "")

project(ZATAmpSim VERSION 0.1.0 LANGUAGES C CXX)

option(GUITAR_PLUGIN "Build the plugin (VST3, on macOS also Audio Unit)" ON)
option(GUITAR_TESTS "Build the tests" ON)
option(GUITAR_WARNINGS_AS_ERRORS "Treat warnings in our own code as errors" OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(MSVC)
    # Like iPlug2, so that the plugin runs without the Visual C++ runtime. The sources are UTF-8
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    add_compile_options(/utf-8 /MP /wd4244 /wd4305)
    add_compile_definitions(NOMINMAX _USE_MATH_DEFINES)
    set(GUITAR_WARNINGS /W4 /wd4324 $<$<BOOL:${GUITAR_WARNINGS_AS_ERRORS}>:/WX>)
else()
    set(GUITAR_WARNINGS -Wall -Wextra -Wshadow $<$<BOOL:${GUITAR_WARNINGS_AS_ERRORS}>:-Werror>)
endif()

include(cmake/Dependencies.cmake)

add_subdirectory(dsp_core)

add_executable(guitar_render tools/render.cpp)
target_link_libraries(guitar_render PRIVATE dsp_core)
target_compile_options(guitar_render PRIVATE ${GUITAR_WARNINGS})

if(GUITAR_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
if(GUITAR_PLUGIN)
    add_subdirectory(plugin)
endif()
