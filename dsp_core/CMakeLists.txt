# The whole sound engine as a static library. It knows neither the plugin framework nor the user interface.
find_package(Threads REQUIRED)

# New modules in src/modules are found by themselves. CMake checks for new files at every build.
file(GLOB_RECURSE DSP_CORE_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.h
    ${CMAKE_CURRENT_SOURCE_DIR}/include/*.h)
add_library(dsp_core STATIC ${DSP_CORE_SOURCES})
target_include_directories(dsp_core PUBLIC include)
target_link_libraries(dsp_core PUBLIC Threads::Threads PRIVATE nlohmann_json::nlohmann_json)
set_target_properties(dsp_core PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_VISIBILITY_PRESET hidden)
target_compile_options(dsp_core PRIVATE ${GUITAR_WARNINGS})
if(NOT MSVC)
    # Loops over samples profit from the full vectorizer. Results stay exact, unlike with -ffast-math
    target_compile_options(dsp_core PRIVATE $<$<CONFIG:Release,RelWithDebInfo>:-O3>)
endif()
