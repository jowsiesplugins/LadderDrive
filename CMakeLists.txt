cmake_minimum_required(VERSION 3.22)
project(LadderDrive VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
# Windows: link the C++ runtime statically, so users don't need the Visual C++ Redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Unit tests (DSP model + level constants; no JUCE needed). Normal builds skip them.
#   cmake -B build-tests -DLD_TESTS_ONLY=ON && cmake --build build-tests && ctest --test-dir build-tests --output-on-failure
option(LD_TESTS "Also build the unit tests" OFF)
option(LD_TESTS_ONLY "Build only the unit tests (skips JUCE and the plug-in)" OFF)
if(LD_TESTS OR LD_TESTS_ONLY)
    enable_testing()
    add_executable(ladderdrive_tests tests/test_dsp.cpp)
    target_include_directories(ladderdrive_tests PRIVATE Source tests)
    if(MSVC)
        target_compile_definitions(ladderdrive_tests PRIVATE _USE_MATH_DEFINES NOMINMAX)
    endif()
    add_test(NAME dsp COMMAND ladderdrive_tests)
endif()
if(LD_TESTS_ONLY)
    return()
endif()

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

# AU exists only on macOS; LV2 only on Linux. AAX (Pro Tools) on macOS and Windows: JUCE 8.0.4 includes the AAX SDK (2.8).
# Windows: installing into C:\Program Files\Common Files needs admin rights, so build_windows.bat copies the plug-ins instead of the build.
if(APPLE)
    set(LD_FORMATS AU VST3 AAX Standalone)
    set(LD_COPY TRUE)
elseif(WIN32)
    set(LD_FORMATS VST3 AAX Standalone)
    set(LD_COPY FALSE)
else()   # Linux: VST3 and LV2 (no AU or AAX there); built and packaged by GitHub Actions
    set(LD_FORMATS VST3 LV2 Standalone)
    set(LD_COPY FALSE)
endif()

# Plug-in identity. Never change the manufacturer and plug-in codes after release: hosts use them to recall sessions.
juce_add_plugin(LadderDrive
    COMPANY_NAME "Jowsie's Plug-ins"
    COMPANY_WEBSITE "https://jowsiesplugins.github.io/ladderdrive/"
    BUNDLE_ID com.jowsiesplugins.LadderDrive
    PLUGIN_MANUFACTURER_CODE Jows
    PLUGIN_CODE Ldrv
    FORMATS ${LD_FORMATS}
    PRODUCT_NAME "LadderDrive"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    COPY_PLUGIN_AFTER_BUILD ${LD_COPY}
    MICROPHONE_PERMISSION_ENABLED TRUE   # the stand-alone app asks before it uses the audio input
    MICROPHONE_PERMISSION_TEXT "LadderDrive uses the audio input to process the sound of your instrument."
    AAX_CATEGORY Harmonic
    LV2URI "https://jowsiesplugins.github.io/ladderdrive/lv2"   # LV2 identity: never change after release, like the codes above
    AAX_COPY_DIR "${CMAKE_BINARY_DIR}/AAX")   # Pro Tools' folder needs admin rights: build_mac.sh opens the folder to drag it from

juce_add_binary_data(LadderDriveAssets SOURCES
    ui/slider.png ui/track.png ui/btn_off.png ui/btn_y.png ui/btn_b.png ui/dot.png ui/wedge.png
    ui/g_clean.png ui/g_dist.png ui/lp.png ui/hp.png ui/w_sine.png ui/w_tri.png ui/w_rand.png ui/w_sq.png
    ui/BalooBhai2-Bold.ttf ui/BalooBhai2-ExtraBold.ttf ui/Baloo2-Bold.ttf ui/plate.jpg ui/wear.png)

target_sources(LadderDrive PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(LadderDrive PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
if(MSVC)
    target_compile_definitions(LadderDrive PRIVATE _USE_MATH_DEFINES NOMINMAX)   # M_PI in <cmath>; no min/max macros
    target_compile_options(LadderDrive PRIVATE /utf-8 /bigobj)
endif()

target_link_libraries(LadderDrive PRIVATE
    LadderDriveAssets juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
