# A plugin for tests, never shipped or released: DeluQ's shell, windows and presets with the board's own engine (../../../engine/board). Its
# name, codes and bundle ID are its own, so that no host takes it for DeluQ.
include(../data.cmake)
include(../sources.cmake)
juce_add_plugin(DeluqBoardForTests
    VERSION ${PROJECT_VERSION}
    COMPANY_NAME "DeluQ"
    BUNDLE_ID dev.ericdahl.deluq.tests.board
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Dluq
    PLUGIN_CODE Dlqb
    FORMATS VST3
    VST3_CATEGORIES "Instrument|Synth"
    PRODUCT_NAME "DeluqBoardForTests"
)
set(board_COMMON "${CMAKE_SOURCE_DIR}/common/block_resampler.cpp" "${CMAKE_SOURCE_DIR}/common/rate_converter.cpp")
target_sources(DeluqBoardForTests PRIVATE ${DELUQ_PLUGIN_SOURCES} ${DELUQ_SHELL_SOURCES} ${DELUQ_ENGINE_SOURCES} ${board_COMMON})
target_include_directories(DeluqBoardForTests PRIVATE ${CMAKE_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/plugins/deluq)
target_compile_definitions(DeluqBoardForTests PUBLIC
    DELUQ_VERSION="${PROJECT_VERSION}"
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)
target_link_libraries(DeluqBoardForTests
    PRIVATE
        DeluqFonts
        DeluqPresets
        BoardEngine
        r8brain
        juce::juce_recommended_config_flags
        deluge_build_options
    PUBLIC
        juce::juce_audio_utils
)

include(${CMAKE_SOURCE_DIR}/tests/trial_host/trial_host.cmake)
