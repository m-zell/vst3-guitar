set(IPLUG2_DIR ${iplug2_SOURCE_DIR})
set(IPLUG2_CXX_STANDARD 20)
set(IPLUG_DEPLOY_PLUGINS OFF CACHE BOOL "" FORCE) # do not install the plugin while building
include(${IPLUG2_DIR}/iPlug2.cmake)
find_package(iPlug2 REQUIRED)

set(GUITAR_FORMATS VST3)
if(APPLE)
    list(APPEND GUITAR_FORMATS AU)
endif()

iplug_add_plugin(ZATAmpSim
    SOURCES
        config.h
        Drawing.cpp
        Drawing.h
        Editor.cpp
        EditorControls.cpp
        EditorControls.h
        EditorHost.h
        Plugin.cpp
        Plugin.h
        PresetControls.cpp
        PresetControls.h
        Presets.cpp
        RoutingLayout.cpp
        RoutingLayout.h
        RoutingView.cpp
        RoutingView.h
        Theme.h
    RESOURCES
        resources/fonts/Roboto-Medium.ttf
        resources/fonts/Roboto-Regular.ttf
    FORMATS ${GUITAR_FORMATS}
    LINK dsp_core)
