add_executable(deluge_vst_smoke_tests
    unit/bootstrap_smoke_test.cpp
)

target_link_libraries(deluge_vst_smoke_tests
    PRIVATE
        deluge_vst_common
        Catch2::Catch2WithMain
        deluge_build_options
)

add_executable(deluge_core_ws1_tests
    unit/multi_instance_isolation_test.cpp
    rt_safety/rt_global_new_trap.cpp
)

target_link_libraries(deluge_core_ws1_tests
    PRIVATE
        deluge_core
        Catch2::Catch2WithMain
        deluge_build_options
)

add_executable(deluge_core_ws2_tests
    unit/xml_memory_io_test.cpp
)

target_compile_definitions(deluge_core_ws2_tests
    PRIVATE
        DELUGE_VST_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
)

target_link_libraries(deluge_core_ws2_tests
    PRIVATE
        deluge_core
        Catch2::Catch2WithMain
        deluge_build_options
)

add_executable(deluge_core_ws3_tests
    rt_safety/rt_global_new_trap.cpp
    rt_safety/rt_no_alloc_test.cpp
    rt_safety/sample_rate_and_block_size_test.cpp
    unit/transport_sync_test.cpp
)

target_link_libraries(deluge_core_ws3_tests
    PRIVATE
        deluge_vst_common
        Catch2::Catch2WithMain
        deluge_build_options
)

add_executable(deluge_synth_ws4_tests
    rt_safety/rt_global_new_trap.cpp
    unit/patch_cable_bridge_test.cpp
    unit/synth_golden_and_state_test.cpp
    unit/synth_editor_smoke_test.cpp
    ../plugins/deluge_synth/SynthProcessor.cpp
    ../plugins/deluge_synth/ModMatrixPanel.cpp
    ../plugins/deluge_synth/SynthMainView.cpp
    ../plugins/deluge_synth/SynthEditor.cpp
)

target_compile_definitions(deluge_synth_ws4_tests
    PRIVATE
        DELUGE_VST_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
        JucePlugin_Name="DelugeSynth"
)

target_include_directories(deluge_synth_ws4_tests
    PRIVATE
        ${CMAKE_SOURCE_DIR}
)

target_link_libraries(deluge_synth_ws4_tests
    PRIVATE
        deluge_vst_common
        Catch2::Catch2WithMain
        deluge_build_options
)

add_executable(deluge_fx_ws5_tests
    rt_safety/rt_global_new_trap.cpp
    unit/fx_processing_test.cpp
    unit/fx_editor_smoke_test.cpp
    ../plugins/deluge_fx/FxProcessor.cpp
    ../plugins/deluge_fx/FxRackView.cpp
    ../plugins/deluge_fx/FxEditor.cpp
)

target_compile_definitions(deluge_fx_ws5_tests
    PRIVATE
        DELUGE_VST_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
        JucePlugin_Name="DelugeFX"
)

target_include_directories(deluge_fx_ws5_tests
    PRIVATE
        ${CMAKE_SOURCE_DIR}
)

target_link_libraries(deluge_fx_ws5_tests
    PRIVATE
        deluge_vst_common
        Catch2::Catch2WithMain
        deluge_build_options
)

add_executable(deluge_core_ws6_embedded_audio_tests
    unit/audio_embedded_dsp_test.cpp
    rt_safety/rt_global_new_trap.cpp
)

target_compile_definitions(deluge_core_ws6_embedded_audio_tests
    PRIVATE
        DELUGE_VST_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
)

target_link_libraries(deluge_core_ws6_embedded_audio_tests
    PRIVATE
        deluge_core
        Catch2::Catch2WithMain
        deluge_build_options
)

add_executable(deluge_ui_widgets_tests
    unit/ui_widgets_test.cpp
    ../plugins/deluge_synth/SynthProcessor.cpp
    ../plugins/deluge_synth/ModMatrixPanel.cpp
    ../plugins/deluge_synth/SynthMainView.cpp
    ../plugins/deluge_synth/SynthEditor.cpp
)

target_compile_definitions(deluge_ui_widgets_tests
    PRIVATE
        DELUGE_VST_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
        JucePlugin_Name="DelugeSynth"
)

target_include_directories(deluge_ui_widgets_tests
    PRIVATE
        ${CMAKE_SOURCE_DIR}
)

target_link_libraries(deluge_ui_widgets_tests
    PRIVATE
        deluge_vst_common
        Catch2::Catch2WithMain
        deluge_build_options
)

# DeluQ's plugin: the same sources with DELUQ_PLUGIN (../plugins/deluq)
add_executable(deluq_plugin_tests
    unit/deluq_plugin_test.cpp
    ../plugins/deluq/DeluqEditor.cpp
    ../plugins/deluq/DeluqPresetList.cpp
    ../plugins/deluge_synth/SynthProcessor.cpp
)
target_compile_definitions(deluq_plugin_tests PRIVATE DELUQ_PLUGIN=1 JucePlugin_Name="DeluQ"
    DELUGE_VST_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
target_include_directories(deluq_plugin_tests PRIVATE ${CMAKE_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/plugins/deluq)
target_link_libraries(deluq_plugin_tests PRIVATE DeluqPresets deluge_vst_common Catch2::Catch2WithMain deluge_build_options)

add_subdirectory(vst3_smoke_host)

if(DELUGE_VST_ENABLE_TSAN AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # Disable ASLR at test-launch time on Linux kernels with high mmap_rnd_bits so GCC TSan works under ctest.
    # Note: SynthEditorSmokeTest and FxEditorSmokeTest are omitted under TSan because JUCE GUI/X11/FreeType
    # fontconfig initialization spawns background threads and triggers third-party TSan reports outside our DSP/state code.
    set(_tsan_launcher setarch ${CMAKE_HOST_SYSTEM_PROCESSOR} -R)
    add_test(NAME MultiInstanceIsolationTest
        COMMAND ${_tsan_launcher} $<TARGET_FILE:deluge_core_ws1_tests> "MultiInstanceIsolationTest*"
    )
    add_test(NAME RtAllocGuardTest
        COMMAND ${_tsan_launcher} $<TARGET_FILE:deluge_core_ws1_tests> "RtAllocGuard*"
    )
    add_test(NAME BootstrapSmokeTest
        COMMAND ${_tsan_launcher} $<TARGET_FILE:deluge_vst_smoke_tests>
    )
    add_test(NAME XmlMemoryIoTest
        COMMAND ${_tsan_launcher} $<TARGET_FILE:deluge_core_ws2_tests> "XmlMemoryIoTest*"
    )
    add_test(NAME XmlPresetRoundTrip
        COMMAND ${_tsan_launcher} $<TARGET_FILE:deluge_core_ws2_tests> "XmlPresetRoundTrip*"
    )
    add_test(NAME RtNoAllocTest
        COMMAND ${_tsan_launcher} $<TARGET_FILE:deluge_core_ws3_tests> "RtNoAllocTest*"
    )
    add_test(NAME SampleRateAndBlockSizeTest
        COMMAND ${_tsan_launcher} $<TARGET_FILE:deluge_core_ws3_tests> "SampleRateAndBlockSizeTest*"
    )
    add_test(NAME TransportSyncTest
        COMMAND ${_tsan_launcher} $<TARGET_FILE:deluge_core_ws3_tests> "TransportSyncTest*"
    )
    add_test(NAME SynthGoldenAndStateTest
        COMMAND ${_tsan_launcher} $<TARGET_FILE:deluge_synth_ws4_tests> "SynthGoldenAndStateTest*"
    )
    add_test(NAME PatchCableBridgeTest
        COMMAND ${_tsan_launcher} $<TARGET_FILE:deluge_synth_ws4_tests> "PatchCableBridgeTest*"
    )
    add_test(NAME FxProcessingTest
        COMMAND ${_tsan_launcher} $<TARGET_FILE:deluge_fx_ws5_tests> "FxProcessingTest*"
    )
    add_test(NAME EmbeddedAudioDspTest
        COMMAND ${_tsan_launcher} $<TARGET_FILE:deluge_core_ws6_embedded_audio_tests> "EmbeddedAudioDspTest*"
    )
else()
    if(WIN32)
        set(_deluge_catch_discovery_mode PRE_TEST)
    else()
        set(_deluge_catch_discovery_mode POST_BUILD)
    endif()
    catch_discover_tests(deluge_vst_smoke_tests DISCOVERY_MODE ${_deluge_catch_discovery_mode})
    catch_discover_tests(deluge_core_ws1_tests DISCOVERY_MODE ${_deluge_catch_discovery_mode})
    catch_discover_tests(deluge_core_ws2_tests DISCOVERY_MODE ${_deluge_catch_discovery_mode})
    catch_discover_tests(deluge_core_ws3_tests DISCOVERY_MODE ${_deluge_catch_discovery_mode})
    catch_discover_tests(deluge_synth_ws4_tests DISCOVERY_MODE ${_deluge_catch_discovery_mode})
    catch_discover_tests(deluge_fx_ws5_tests DISCOVERY_MODE ${_deluge_catch_discovery_mode})
    catch_discover_tests(deluge_core_ws6_embedded_audio_tests DISCOVERY_MODE ${_deluge_catch_discovery_mode})
    catch_discover_tests(deluge_ui_widgets_tests DISCOVERY_MODE ${_deluge_catch_discovery_mode})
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

# FM1-8P's no-sound gate in this build
add_executable(trial_gate trial_gate/trial_gate.cpp)
target_include_directories(trial_gate PRIVATE ${CMAKE_SOURCE_DIR}/engine/hosted/fm1-8p/engine)
target_link_libraries(trial_gate PRIVATE deluge_core deluge_build_options)
