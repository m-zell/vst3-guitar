# The whole sound engine as a static library. It knows neither the plugin framework nor the user interface.
find_package(Threads REQUIRED)

# New modules in src/modules are found by themselves. CMake checks for new files at every build.
file(GLOB_RECURSE DSP_CORE_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.h
    ${CMAKE_CURRENT_SOURCE_DIR}/include/*.h)

# Every file directly in src/modules is a module, or several that belong together, and defines a function that is named
# after it: Tremolo.cpp contains registerTremolo(). This writes the function that calls them all. A file that lacks its
# function stops the build with the name of the function. Parts that modules share are in src/modules/parts.
file(GLOB MODULE_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/modules/*.cpp)
set(MODULE_DECLARATIONS "")
set(MODULE_CALLS "")
foreach(file ${MODULE_FILES})
    get_filename_component(name ${file} NAME_WE)
    string(APPEND MODULE_DECLARATIONS "void register${name}(ModuleRegistry& registry);\n")
    string(APPEND MODULE_CALLS "    register${name}(registry);\n")
endforeach()
set(BUILTIN_MODULES ${CMAKE_CURRENT_BINARY_DIR}/BuiltinModules.cpp)
configure_file(src/core/BuiltinModules.cpp.in ${BUILTIN_MODULES} @ONLY)

add_library(dsp_core STATIC ${DSP_CORE_SOURCES} ${BUILTIN_MODULES})
target_include_directories(dsp_core PUBLIC include)
target_link_libraries(dsp_core PUBLIC Threads::Threads PRIVATE nlohmann_json::nlohmann_json)
set_target_properties(dsp_core PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_VISIBILITY_PRESET hidden)
target_compile_options(dsp_core PRIVATE ${GUITAR_WARNINGS})
if(NOT MSVC)
    # Loops over samples profit from the full vectorizer. Results stay exact, unlike with -ffast-math
    target_compile_options(dsp_core PRIVATE $<$<CONFIG:Release,RelWithDebInfo>:-O3>)
endif()
