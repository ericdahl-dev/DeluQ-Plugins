# DeluQ: the plugin with DeluQ's own six synths. Its sound is made by the sources of the plugin this repo began as (../deluge_synth), built
# with DELUQ_PLUGIN: only presets of the six are taken, and the window is DeluQ's. Its name, codes and bundle ID are its own, so it
# stands beside that plugin on a computer that has both.
file(GLOB deluq_PRESETS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/presets/*.XML")
juce_add_binary_data(DeluqPresets NAMESPACE deluq_presets HEADER_NAME DeluqPresets.h SOURCES ${deluq_PRESETS})
set_target_properties(DeluqPresets PROPERTIES POSITION_INDEPENDENT_CODE ON)

# The window's fonts, under the SIL Open Font License (fonts/OFL-*.txt)
file(GLOB deluq_FONTS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/fonts/*.ttf")
juce_add_binary_data(DeluqFonts NAMESPACE deluq_fonts HEADER_NAME DeluqFonts.h SOURCES ${deluq_FONTS})
set_target_properties(DeluqFonts PROPERTIES POSITION_INDEPENDENT_CODE ON)

set(DELUQ_VERSION 0.1.0)
set(DELUQ_VERSION ${DELUQ_VERSION} PARENT_SCOPE)
juce_add_plugin(DeluQ
    VERSION ${DELUQ_VERSION}
    COMPANY_NAME "DeluQ"
    COMPANY_WEBSITE "https://github.com/ericdahl-dev/DeluQ-Plugins"
    BUNDLE_ID dev.ericdahl.deluq.plugin
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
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
    DeluqFace.cpp
    DeluqHelp.cpp
    DeluqKnobs.cpp
    DeluqModel.cpp
    DeluqPen.cpp
    DeluqPlugin.cpp
    DeluqPresetList.cpp
    DeluqWindow.cpp
    DeluqWords.cpp
    ../deluge_synth/SynthProcessor.cpp
)

target_include_directories(DeluQ PRIVATE ${CMAKE_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR})

target_compile_definitions(DeluQ PUBLIC
    DELUQ_PLUGIN=1
    DELUQ_VERSION="${DELUQ_VERSION}"
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(DeluQ
    PRIVATE
        DeluqFonts
        DeluqPresets
        deluge_vst_common
        juce::juce_recommended_config_flags
        deluge_build_options
    PUBLIC
        juce::juce_audio_utils
)

# The licenses travel with the plugin's files, in the bundle: a link isn't enough for them. A Mac's signature covers the bundle, so it is
# made again; a release is signed anew after this.
set(deluq_LICENSES "$<TARGET_FILE_DIR:DeluQ_VST3>/../Resources/Licenses")
set(deluq_HOSTED "${CMAKE_SOURCE_DIR}/engine/hosted")
add_custom_command(TARGET DeluQ_VST3 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${deluq_LICENSES}"
    COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_SOURCE_DIR}/LICENSE" "${CMAKE_SOURCE_DIR}/NOTICE.md"
            "${CMAKE_CURRENT_SOURCE_DIR}/licenses/M24-MIT.txt" "${CMAKE_CURRENT_SOURCE_DIR}/fonts/OFL-Barlow.txt"
            "${CMAKE_CURRENT_SOURCE_DIR}/fonts/OFL-ChakraPetch.txt" "${CMAKE_CURRENT_SOURCE_DIR}/fonts/OFL-Jost.txt"
            "${CMAKE_CURRENT_SOURCE_DIR}/fonts/OFL-Saira.txt" "${deluq_LICENSES}"
    COMMAND ${CMAKE_COMMAND} -E copy "${deluq_HOSTED}/m24/models/stmlib/LICENSE" "${deluq_LICENSES}/M24-stmlib.txt"
    COMMAND ${CMAKE_COMMAND} -E copy "${deluq_HOSTED}/rxl/LICENSE" "${deluq_LICENSES}/RXL-LICENSE.txt"
    COMMAND ${CMAKE_COMMAND} -E copy "${deluq_HOSTED}/rxl/NOTICE.md" "${deluq_LICENSES}/RXL-NOTICE.md"
    COMMAND ${CMAKE_COMMAND} -E copy "${deluq_HOSTED}/bass303/open303/LICENSE" "${deluq_LICENSES}/303-LICENSE.txt"
    COMMAND ${CMAKE_COMMAND} -E copy "${deluq_HOSTED}/fm1-8p/LICENSE" "${deluq_LICENSES}/FM1-8P-LICENSE.txt"
    COMMENT "The licenses that travel with DeluQ" VERBATIM)
if(APPLE)
    add_custom_command(TARGET DeluQ_VST3 POST_BUILD
        COMMAND codesign --force --sign - "$<TARGET_FILE_DIR:DeluQ_VST3>/../.." VERBATIM)
endif()
