add_executable(guitar_tests
    main.cpp
    CoreTests.cpp
    DspTests.cpp
    ChainsawTests.cpp
    IrTests.cpp
    GraphTests.cpp
    EngineTests.cpp
    RoutingTests.cpp
    TemplateTests.cpp
    PresetLibraryTests.cpp
    ${PROJECT_SOURCE_DIR}/plugin/RoutingLayout.cpp
    RealtimeGuard.cpp)
target_link_libraries(guitar_tests PRIVATE dsp_core)
target_include_directories(guitar_tests PRIVATE ${doctest_SOURCE_DIR}/doctest)
target_compile_options(guitar_tests PRIVATE ${GUITAR_WARNINGS})
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_libraries(guitar_tests PRIVATE ${CMAKE_DL_LIBS})
    target_link_options(guitar_tests PRIVATE -rdynamic)
endif()

# One entry per file, so that they run in parallel and a failure is easy to locate
foreach(suite core dsp ir graph engine routing templates library)
    add_test(NAME guitar_${suite} COMMAND guitar_tests --test-suite=${suite})
endforeach()

# Every preset in the repository must load
file(GLOB PRESET_FILES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/presets/*.json)
foreach(preset ${PRESET_FILES})
    get_filename_component(name ${preset} NAME_WE)
    add_test(NAME preset_${name} COMMAND guitar_render --preset ${preset} --list)
endforeach()
