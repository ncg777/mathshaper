cmake_minimum_required(VERSION 3.22)
project(mathshaper VERSION 0.1.0 LANGUAGES C CXX)

include(CTest)
option(MATHSHAPER_BUILD_PLUGIN "Build the JUCE VST3" ON)
set(MATHSHAPER_JUCE_DIR "" CACHE PATH "Use an existing JUCE 8.0.6 source checkout")
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(mathshaper_core STATIC src/core/Curve.cpp src/core/Expression.cpp)
target_include_directories(mathshaper_core PUBLIC src)
set_target_properties(mathshaper_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(mathshaper_core PRIVATE /utf-8 /fp:strict)
else()
    target_compile_options(mathshaper_core PRIVATE -ffp-contract=off)
endif()

if(BUILD_TESTING)
    add_executable(mathshaper_core_tests tests/CoreTests.cpp)
    target_link_libraries(mathshaper_core_tests PRIVATE mathshaper_core)
    add_test(NAME core COMMAND mathshaper_core_tests "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
endif()

if(NOT MATHSHAPER_BUILD_PLUGIN)
    return()
endif()

if(MATHSHAPER_JUCE_DIR)
    add_subdirectory("${MATHSHAPER_JUCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/juce")
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 51a8a6d7aeae7326956d747737ccf1575e61e209
        GIT_PROGRESS TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(mathshaper
    COMPANY_NAME ncg777
    BUNDLE_ID com.ncg777.mathshaper
    PRODUCT_NAME mathshaper
    PLUGIN_MANUFACTURER_CODE Ncgx
    PLUGIN_CODE Mshp
    FORMATS VST3
    VST3_CATEGORIES Fx Distortion
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(mathshaper PRIVATE
    src/dsp/Engine.cpp
    src/plugin/Processor.cpp
    src/plugin/State.cpp
    src/plugin/Editor.cpp)
target_compile_definitions(mathshaper PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_compile_options(mathshaper PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
target_link_libraries(mathshaper PRIVATE
    mathshaper_core juce::juce_audio_processors juce::juce_dsp
    juce::juce_recommended_config_flags)

if(BUILD_TESTING)
    add_executable(mathshaper_processor_tests tests/ProcessorTests.cpp)
    target_link_libraries(mathshaper_processor_tests PRIVATE mathshaper mathshaper_core
        juce::juce_audio_processors juce::juce_dsp)
    add_test(NAME processor COMMAND mathshaper_processor_tests "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
endif()
