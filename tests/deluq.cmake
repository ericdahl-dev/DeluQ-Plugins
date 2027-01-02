# What tests DeluQ and only DeluQ: a file of its own, beside the tests that came from deluge-vst in CMakeLists.txt.

# DeluQ's plugin: the same sources with DELUQ_PLUGIN (../plugins/deluq)
add_executable(deluq_plugin_tests
    unit/deluq_plugin_test.cpp
    unit/deluq_drum_settings_test.cpp
    unit/deluq_knobs_test.cpp
    unit/deluq_put_back_test.cpp
    unit/deluq_random_test.cpp
    unit/deluq_review_test.cpp
    unit/deluq_window_test.cpp
    rt_safety/rt_global_new_trap.cpp
    ../plugins/deluq/DeluqAsked.cpp
    ../plugins/deluq/DeluqEditor.cpp
    ../plugins/deluq/DeluqFace.cpp
    ../plugins/deluq/DeluqHelp.cpp
    ../plugins/deluq/DeluqKnobs.cpp
    ../plugins/deluq/DeluqModel.cpp
    ../plugins/deluq/DeluqPen.cpp
    ../plugins/deluq/DeluqPlugin.cpp
    ../plugins/deluq/DeluqPresetList.cpp
    ../plugins/deluq/DeluqWindow.cpp
    ../plugins/deluq/DeluqWords.cpp
    ../plugins/deluge_synth/SynthProcessor.cpp
)
target_compile_definitions(deluq_plugin_tests PRIVATE DELUQ_PLUGIN=1 DELUQ_VERSION="${PROJECT_VERSION}" JucePlugin_Name="DeluQ"
    DELUGE_VST_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
target_include_directories(deluq_plugin_tests PRIVATE ${CMAKE_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/plugins/deluq)
target_link_libraries(deluq_plugin_tests PRIVATE DeluqFonts DeluqPresets deluge_vst_common Catch2::Catch2WithMain deluge_build_options)
if(NOT (DELUGE_VST_ENABLE_TSAN AND CMAKE_SYSTEM_NAME STREQUAL "Linux"))
    catch_discover_tests(deluq_plugin_tests DISCOVERY_MODE ${_deluge_catch_discovery_mode})
endif()

# The plugin trial's offline host of the engine (trial_render/trial_render.cpp)
add_executable(trial_render trial_render/trial_render.cpp rt_safety/rt_global_new_trap.cpp)
target_link_libraries(trial_render PRIVATE deluge_core deluge_build_options)

# The plugin trial's host of the built VST3 (trial_host/trial_host.cpp)
add_executable(trial_host trial_host/trial_host.cpp)
target_compile_definitions(trial_host PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1)
target_link_libraries(trial_host PRIVATE juce::juce_audio_utils juce::juce_recommended_config_flags deluge_build_options)
target_compile_features(trial_host PRIVATE cxx_std_23)

# The latency trial's onset finder, alone
add_executable(trial_onset_test trial_host/onset_test.cpp)
target_compile_features(trial_onset_test PRIVATE cxx_std_23)
add_test(NAME "Latency trial: the onset finder finds known onsets" COMMAND trial_onset_test)

# FM1-8P's no-sound gate in this build
add_executable(trial_gate trial_gate/trial_gate.cpp)
target_include_directories(trial_gate PRIVATE ${CMAKE_SOURCE_DIR}/engine/hosted/fm1-8p/engine)
target_link_libraries(trial_gate PRIVATE deluge_core deluge_build_options)

# The version a host sees and the ID by which saved sets find DeluQ
get_target_property(_deluq_bundle DeluQ_VST3 JUCE_PLUGIN_ARTEFACT_FILE)
if(NOT (DELUGE_VST_ENABLE_TSAN AND CMAKE_SYSTEM_NAME STREQUAL "Linux"))
    add_test(NAME "DeluQ reports its version to the host" COMMAND trial_host version "${_deluq_bundle}" "${PROJECT_VERSION}")
endif()
if(NOT (DELUGE_VST_ENABLE_TSAN AND CMAKE_SYSTEM_NAME STREQUAL "Linux"))
    # Reported and measured latency agree at every rate and block size (not that it is low: the table is in the log)
    add_test(NAME "DeluQ's reported latency is the one a host measures"
        COMMAND trial_host latency "${_deluq_bundle}" "${CMAKE_CURRENT_SOURCE_DIR}/sounds/presets/M32 CLOSED HAT.XML")
endif()
add_test(NAME "PluginId: DeluQ keeps its VST3 class ID"
    COMMAND ${CMAKE_COMMAND} "-DBUNDLE=${_deluq_bundle}" "-DEXPECTED_CID=ABCDEF019182FAEB446C7571446C7131"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/check_plugin_id.cmake"
)

# DeluQ FX (../plugins/deluq_fx). deluge_fx is there to compare its reverb with
add_executable(deluq_fx_tests
    unit/deluq_fx_test.cpp
    rt_safety/rt_global_new_trap.cpp
    ../plugins/deluq_fx/DeluqFxParameters.cpp
    ../plugins/deluq_fx/DeluqFxProcessor.cpp
    ../plugins/deluq_fx/DeluqFxSound.cpp
    ../plugins/deluge_fx/FxEditor.cpp
    ../plugins/deluge_fx/FxProcessor.cpp
    ../plugins/deluge_fx/FxRackView.cpp
)
target_compile_definitions(deluq_fx_tests PRIVATE JucePlugin_Name="DeluQ FX")
# Both plugins make themselves by a function of this name; the tests call neither
set_source_files_properties(../plugins/deluq_fx/DeluqFxProcessor.cpp PROPERTIES COMPILE_DEFINITIONS createPluginFilter=createDeluqFx)
target_include_directories(deluq_fx_tests PRIVATE ${CMAKE_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/plugins/deluq_fx)
target_link_libraries(deluq_fx_tests PRIVATE deluge_vst_common Catch2::Catch2WithMain deluge_build_options)
get_target_property(_deluq_fx_bundle DeluqFx_VST3 JUCE_PLUGIN_ARTEFACT_FILE)
if(NOT (DELUGE_VST_ENABLE_TSAN AND CMAKE_SYSTEM_NAME STREQUAL "Linux"))
    catch_discover_tests(deluq_fx_tests DISCOVERY_MODE ${_deluge_catch_discovery_mode})
    add_test(NAME "DeluQ FX reports its version to the host" COMMAND trial_host version "${_deluq_fx_bundle}" "${PROJECT_VERSION}")
endif()
add_test(NAME "PluginId: DeluQ FX keeps its VST3 class ID"
    COMMAND ${CMAKE_COMMAND} "-DBUNDLE=${_deluq_fx_bundle}" "-DEXPECTED_CID=ABCDEF019182FAEB446C7571446C7166"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/check_plugin_id.cmake"
)
