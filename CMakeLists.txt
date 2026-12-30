cmake_minimum_required(VERSION 3.22)
project(HadrohHidup VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
# No Visual C++ redistributable needed on the user's PC.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")

include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE GIT_TAG 8.0.15 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(HadrohHidup
    FORMATS VST3
    PRODUCT_NAME "Hadroh Hidup"
    COMPANY_NAME "diSKY"
    PLUGIN_MANUFACTURER_CODE Dsky
    PLUGIN_CODE Hdrh)
target_sources(HadrohHidup PRIVATE src/Plugin.cpp)
target_compile_definitions(HadrohHidup PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(HadrohHidup PRIVATE juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)

enable_testing()
add_executable(dsp_test tests/dsp_test.cpp)
add_test(NAME dsp COMMAND dsp_test)

add_executable(snapshot tests/snapshot.cpp)
target_link_libraries(snapshot PRIVATE HadrohHidup)
target_compile_definitions(snapshot PRIVATE $<TARGET_PROPERTY:HadrohHidup,COMPILE_DEFINITIONS>)
target_include_directories(snapshot PRIVATE $<TARGET_PROPERTY:HadrohHidup,INCLUDE_DIRECTORIES>)
