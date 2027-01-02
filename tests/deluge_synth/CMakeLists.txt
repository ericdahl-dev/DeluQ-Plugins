# A plugin for tests, never shipped: DeluQ's shell and engine with the Deluge's own synths and their screens (SynthProcessor.h). The
# comparison with the board plays the sounds through it that DeluQ refuses (../board/play_plugin.sh). Its codes are no plugin's.
juce_add_plugin(DelugeSynthForTests
    VERSION ${PROJECT_VERSION}
    COMPANY_NAME "DeluQ"
    BUNDLE_ID dev.ericdahl.deluq.tests.synth
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Dluq
    PLUGIN_CODE Dlqt
    FORMATS VST3
    VST3_CATEGORIES "Instrument|Synth"
    PRODUCT_NAME "DelugeSynthForTests"
)
target_sources(DelugeSynthForTests PRIVATE SynthProcessor.cpp ${DELUQ_SCREEN_SOURCES} ${DELUQ_SHELL_SOURCES} ${DELUQ_ENGINE_SOURCES})
target_include_directories(DelugeSynthForTests PRIVATE ${CMAKE_SOURCE_DIR})
target_compile_definitions(DelugeSynthForTests PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(DelugeSynthForTests
    PRIVATE
        deluge_vst_common
        juce::juce_recommended_config_flags
        deluge_build_options
    PUBLIC
        juce::juce_audio_utils
)
