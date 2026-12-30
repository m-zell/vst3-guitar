# Every dependency has a permissive licence and a fixed version. See THIRD_PARTY_LICENSES.md before adding one.
include(FetchContent)

FetchContent_Declare(nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.12.0
    GIT_SHALLOW ON)
set(JSON_BuildTests OFF CACHE INTERNAL "")
set(JSON_Install OFF CACHE INTERNAL "")
FetchContent_MakeAvailable(nlohmann_json)

if(GUITAR_TESTS)
    FetchContent_Declare(doctest
        GIT_REPOSITORY https://github.com/doctest/doctest.git
        GIT_TAG v2.5.3
        GIT_SHALLOW ON
        SOURCE_SUBDIR none) # only the header is needed
    FetchContent_MakeAvailable(doctest)
endif()

if(GUITAR_PLUGIN)
    # Only downloaded, iPlug2.cmake in plugin/CMakeLists.txt does the rest
    FetchContent_Declare(iplug2
        GIT_REPOSITORY https://github.com/iPlug2/iPlug2.git
        GIT_TAG 04619fa22e87946e4a01a95dff5b0c7fb4d91f2b
        SOURCE_SUBDIR none)
    FetchContent_MakeAvailable(iplug2)
    FetchContent_Declare(vst3sdk
        GIT_REPOSITORY https://github.com/steinbergmedia/vst3sdk.git
        GIT_TAG v3.8.1_build_84
        GIT_SHALLOW ON
        GIT_SUBMODULES base pluginterfaces public.sdk
        SOURCE_DIR ${iplug2_SOURCE_DIR}/Dependencies/IPlug/VST3_SDK
        SOURCE_SUBDIR none)
    FetchContent_MakeAvailable(vst3sdk)
endif()
