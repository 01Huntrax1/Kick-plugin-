cmake_minimum_required(VERSION 3.22)
project(Cetanu VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(CETANU_BUILD_PLUGIN "Build the JUCE plugin (needs network once, to fetch JUCE)" ON)
option(CETANU_BUILD_TESTS  "Build core tests and the kickgen CLI" ON)
option(CETANU_USE_CCACHE   "Use sccache / ccache when one is installed (CI sets its own launcher)" ON)

# compiler cache: a rebuild only recompiles what changed, JUCE included
if(CETANU_USE_CCACHE AND NOT CMAKE_CXX_COMPILER_LAUNCHER AND NOT CMAKE_GENERATOR MATCHES "Xcode|Visual Studio")
    find_program(CETANU_CCACHE NAMES sccache ccache)
    if(CETANU_CCACHE)
        message(STATUS "Compiler cache: ${CETANU_CCACHE}")
        set(CMAKE_C_COMPILER_LAUNCHER   ${CETANU_CCACHE})
        set(CMAKE_CXX_COMPILER_LAUNCHER ${CETANU_CCACHE})
        set(CMAKE_OBJCXX_COMPILER_LAUNCHER ${CETANU_CCACHE})
    endif()
endif()

# ---- core: no JUCE dependency, tested from the command line -------------------
add_library(kickcore STATIC core/KickCore.cpp core/KickRack.cpp core/KickFxExtra.cpp
        core/KickWt.cpp)
target_include_directories(kickcore PUBLIC core)
find_package(Threads REQUIRED)
target_link_libraries(kickcore PUBLIC Threads::Threads)

if(CETANU_BUILD_TESTS)
    enable_testing()
    add_executable(kick_tests tests/test_core.cpp)
    target_link_libraries(kick_tests PRIVATE kickcore)
    # the one big test main() keeps many patches on the stack; MSVC's default of 1 MB is not enough
    if(MSVC)
        target_link_options(kick_tests PRIVATE /STACK:16777216)
    endif()
    add_test(NAME kick_core COMMAND kick_tests)

    add_executable(kickgen tools/kickgen.cpp)
    target_link_libraries(kickgen PRIVATE kickcore)
endif()

# ---- plugin ------------------------------------------------------------------
if(CETANU_BUILD_PLUGIN)
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.6
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)

    set(KF_FORMATS VST3 Standalone)
    if(APPLE)
        list(APPEND KF_FORMATS AU)
    endif()

    juce_add_plugin(Cetanu
        COMPANY_NAME "Cetanu"
        PLUGIN_MANUFACTURER_CODE Ctnu
        PLUGIN_CODE Ctn1
        FORMATS ${KF_FORMATS}
        PRODUCT_NAME "Cetanu"
        IS_SYNTH TRUE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE
        VST3_CATEGORIES Instrument Synth
        AU_MAIN_TYPE kAudioUnitType_MusicDevice)

    target_sources(Cetanu PRIVATE
        plugin/PluginProcessor.cpp
        plugin/PluginEditor.cpp
        plugin/FxViews.cpp
        plugin/ModViews.cpp plugin/WtView.cpp plugin/WtEditor.cpp plugin/FtEditor.cpp
        plugin/PluginFactory.cpp
        plugin/njo/NjoTheme.cpp
        plugin/njo/NjoManagerStore.cpp
        plugin/njo/NjoFactorySamples.cpp plugin/njo/NjoFactoryWavetables.cpp)

    target_compile_definitions(Cetanu PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0)

    if(CETANU_BUILD_TESTS)
        juce_add_console_app(CetanuProcessorTest PRODUCT_NAME "CetanuProcessorTest")
        target_sources(CetanuProcessorTest PRIVATE
            tests/test_plugin.cpp plugin/PluginProcessor.cpp plugin/PluginEditor.cpp
        plugin/FxViews.cpp
        plugin/ModViews.cpp plugin/WtView.cpp plugin/WtEditor.cpp plugin/FtEditor.cpp
            plugin/PluginFactory.cpp plugin/njo/NjoTheme.cpp plugin/njo/NjoManagerStore.cpp plugin/njo/NjoFactorySamples.cpp plugin/njo/NjoFactoryWavetables.cpp)
        target_include_directories(CetanuProcessorTest PRIVATE plugin plugin/njo)
        target_compile_definitions(CetanuProcessorTest PRIVATE
            JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1 JUCE_MODAL_LOOPS_PERMITTED=1
            JUCE_MODULE_AVAILABLE_juce_audio_utils=1)
        target_link_libraries(CetanuProcessorTest PRIVATE kickcore juce::juce_audio_utils
            juce::juce_audio_processors juce::juce_recommended_config_flags)
        add_test(NAME plugin_processor COMMAND CetanuProcessorTest)
    endif()

    target_include_directories(Cetanu PRIVATE plugin plugin/njo)
    target_link_libraries(Cetanu
        PRIVATE kickcore
                juce::juce_audio_utils
                juce::juce_audio_formats
                juce::juce_dsp
        PUBLIC  juce::juce_recommended_config_flags
                juce::juce_recommended_warning_flags)
endif()
