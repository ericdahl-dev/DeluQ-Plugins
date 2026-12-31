# DeluQ Space: the song's reverb and HAZE as an effect for a DAW's return tracks. Its name, codes and bundle ID are its own.
juce_add_plugin(DeluqSpace
    VERSION ${PROJECT_VERSION}
    COMPANY_NAME "DeluQ"
    COMPANY_WEBSITE "https://github.com/ericdahl-dev/DeluQ-Plugins"
    BUNDLE_ID dev.ericdahl.deluq.space
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Dluq
    PLUGIN_CODE Dlsp
    FORMATS VST3
    VST3_CATEGORIES "Fx|Reverb"
    PRODUCT_NAME "DeluQ Space"
)

target_sources(DeluqSpace PRIVATE SpaceParameters.cpp SpaceProcessor.cpp SpaceSound.cpp)
target_include_directories(DeluqSpace PRIVATE ${CMAKE_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(DeluqSpace PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(DeluqSpace
    PRIVATE
        deluge_vst_common
        juce::juce_recommended_config_flags
        deluge_build_options
    PUBLIC
        juce::juce_audio_utils
)

# The licenses travel with the plugin's files, as DeluQ's do (../deluq/CMakeLists.txt)
set(space_LICENSES "$<TARGET_FILE_DIR:DeluqSpace_VST3>/../Resources/Licenses")
add_custom_command(TARGET DeluqSpace_VST3 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${space_LICENSES}"
    COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_SOURCE_DIR}/LICENSE" "${CMAKE_SOURCE_DIR}/NOTICE.md"
            "${CMAKE_CURRENT_SOURCE_DIR}/licenses/HAZE-MIT.txt" "${space_LICENSES}"
    COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_SOURCE_DIR}/engine/hosted/m24/models/stmlib/LICENSE" "${space_LICENSES}/HAZE-stmlib.txt"
    COMMENT "The licenses that travel with DeluQ Space" VERBATIM)
if(APPLE)
    add_custom_command(TARGET DeluqSpace_VST3 POST_BUILD
        COMMAND codesign --force --sign - "$<TARGET_FILE_DIR:DeluqSpace_VST3>/../.." VERBATIM)
endif()
