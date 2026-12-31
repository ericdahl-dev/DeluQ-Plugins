# DeluQ: the plugin with DeluQ's own six synths. Its sound is made by the sources of the plugin this repo began as (../deluge_synth), built
# with DELUQ_PLUGIN: only presets of the six are taken, and the window is DeluQ's. Its name, codes and bundle ID are its own, so it
# stands beside that plugin on a computer that has both.
file(GLOB deluq_PRESETS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/presets/*.XML")
juce_add_binary_data(DeluqPresets NAMESPACE deluq_presets HEADER_NAME DeluqPresets.h SOURCES ${deluq_PRESETS})
set_target_properties(DeluqPresets PROPERTIES POSITION_INDEPENDENT_CODE ON)

juce_add_plugin(DeluQ
    VERSION 0.1.0
    COMPANY_NAME "DeluQ"
    COMPANY_WEBSITE "https://github.com/ericdahl-dev/DeluQ-Plugins"
    BUNDLE_ID dev.ericdahl.deluq.plugin
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Dluq
    PLUGIN_CODE Dlq1
    FORMATS VST3
    VST3_CATEGORIES "Instrument|Synth"
    PRODUCT_NAME "DeluQ"
)

target_sources(DeluQ PRIVATE
    DeluqAsked.cpp
    DeluqEditor.cpp
    DeluqKnobs.cpp
    DeluqModel.cpp
    DeluqPlugin.cpp
    DeluqPresetList.cpp
    DeluqWords.cpp
    ../deluge_synth/SynthProcessor.cpp
)

target_include_directories(DeluQ PRIVATE ${CMAKE_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR})

target_compile_definitions(DeluQ PUBLIC
    DELUQ_PLUGIN=1
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(DeluQ
    PRIVATE
        DeluqPresets
        deluge_vst_common
        juce::juce_recommended_config_flags
        deluge_build_options
    PUBLIC
        juce::juce_audio_utils
)
