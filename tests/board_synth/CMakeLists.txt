# A plugin and an app for tests, never shipped or released: DeluQ's shell with the board's engine, which plays one plain sound of the
# Deluge's own here (BoardSynth.h). Its name, codes and bundle ID are no other's, and say that it is for tests.
juce_add_plugin(DelugeSynthBoardForTests
    VERSION ${PROJECT_VERSION}
    COMPANY_NAME "DeluQ"
    BUNDLE_ID dev.ericdahl.deluq.tests.board-synth
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Dluq
    PLUGIN_CODE Dlqs
    FORMATS VST3 Standalone
    VST3_CATEGORIES "Instrument|Synth"
    PRODUCT_NAME "DelugeSynthBoardForTests"
)
set(screens "${CMAKE_SOURCE_DIR}/plugins/deluq/deluge_screens")
set(board_SYNTH "${CMAKE_CURRENT_SOURCE_DIR}/BoardSynth.cpp" "${CMAKE_SOURCE_DIR}/plugins/deluq/DeluqPresetList.cpp"
    "${screens}/SoundPage.cpp" "${screens}/ui/deluge_knob.cpp" "${screens}/ui/deluge_look_and_feel.cpp" "${screens}/ui/envelope_graph.cpp"
    "${screens}/ui/filter_curve_display.cpp" ${DELUQ_SHELL_SOURCES} ${DELUQ_ENGINE_SOURCES} ${board_COMMON})
target_sources(DelugeSynthBoardForTests PRIVATE ${board_SYNTH})
target_include_directories(DelugeSynthBoardForTests PRIVATE ${CMAKE_SOURCE_DIR})
target_compile_definitions(DelugeSynthBoardForTests PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(DelugeSynthBoardForTests
    PRIVATE
        DeluqPresets
        BoardEngine
        r8brain
        juce::juce_recommended_config_flags
        deluge_build_options
    PUBLIC
        juce::juce_audio_utils
)

# The page: that it shows and turns the engine's settings, its pictures, and a WAV with some of them turned
add_executable(board_page_test page_test.cpp ${board_SYNTH})
target_include_directories(board_page_test PRIVATE ${CMAKE_SOURCE_DIR})
target_compile_definitions(board_page_test PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1)
target_link_libraries(board_page_test PRIVATE DeluqPresets BoardEngine r8brain juce::juce_audio_utils
    juce::juce_recommended_config_flags deluge_build_options)
