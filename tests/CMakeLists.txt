# New files called *Tests.cpp are found by themselves
file(GLOB TEST_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*Tests.cpp)
add_executable(guitar_tests
    main.cpp
    ${TEST_FILES}
    ${PROJECT_SOURCE_DIR}/plugin/RoutingLayout.cpp
    RealtimeGuard.cpp)
target_link_libraries(guitar_tests PRIVATE dsp_core)
target_include_directories(guitar_tests PRIVATE ${doctest_SOURCE_DIR}/doctest)
target_compile_options(guitar_tests PRIVATE ${GUITAR_WARNINGS})
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_libraries(guitar_tests PRIVATE ${CMAKE_DL_LIBS})
    target_link_options(guitar_tests PRIVATE -rdynamic)
endif()

# One entry per suite, so that they run in parallel and a failure is easy to locate
set(TEST_SUITES "")
foreach(file ${TEST_FILES})
    file(STRINGS ${file} suite REGEX "^TEST_SUITE_BEGIN")
    if(NOT suite MATCHES "\"([a-z_]+)\"")
        message(FATAL_ERROR "${file} needs TEST_SUITE_BEGIN with a name, otherwise its tests do not run")
    endif()
    list(APPEND TEST_SUITES ${CMAKE_MATCH_1})
endforeach()
list(REMOVE_DUPLICATES TEST_SUITES)
foreach(suite ${TEST_SUITES})
    add_test(NAME guitar_${suite} COMMAND guitar_tests --test-suite=${suite})
endforeach()

# Every preset in the repository must load
file(GLOB PRESET_FILES CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/presets/*.json)
foreach(preset ${PRESET_FILES})
    get_filename_component(name ${preset} NAME_WE)
    add_test(NAME preset_${name} COMMAND guitar_render --preset ${preset} --list)
endforeach()
