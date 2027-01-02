include(${CMAKE_SOURCE_DIR}/plugins/deluq/sources.cmake)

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
    unit/preset_handoff_test.cpp
    unit/rate_converter_test.cpp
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
    unit/synth_timing_test.cpp
    unit/synth_playing_and_saving_test.cpp
    unit/synth_random_test.cpp
    unit/synth_editor_smoke_test.cpp
    deluge_synth/SynthProcessor.cpp
    ${DELUQ_SCREEN_SOURCES}
    ${DELUQ_SHELL_SOURCES}
    ${DELUQ_ENGINE_SOURCES}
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
    unit/fx_random_test.cpp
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
    deluge_synth/SynthProcessor.cpp
    ${DELUQ_SCREEN_SOURCES}
    ${DELUQ_SHELL_SOURCES}
    ${DELUQ_ENGINE_SOURCES}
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

# For the comparison with the board (board/play_plugin.sh)
option(DELUQ_BUILD_TEST_PLUGIN "Build the test plugin with the Deluge's own synths" OFF)
if(DELUQ_BUILD_TEST_PLUGIN)
    add_subdirectory(deluge_synth)
endif()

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
endif()

# The plugin IDs that DAW projects refer to, read from the built VST3 bundles
foreach(_plugin_id "DelugeFX=ABCDEF019182FAEB446C7567446C6678")
    string(REPLACE "=" ";" _plugin_id "${_plugin_id}")
    list(GET _plugin_id 0 _plugin)
    if(NOT TARGET ${_plugin}_VST3) # DeluQ builds it only with DELUQ_BUILD_ORIGINALS
        continue()
    endif()
    list(GET _plugin_id 1 _cid)
    get_target_property(_bundle ${_plugin}_VST3 JUCE_PLUGIN_ARTEFACT_FILE)
    add_test(NAME "PluginId: ${_plugin} keeps its VST3 class ID"
        COMMAND ${CMAKE_COMMAND} "-DBUNDLE=${_bundle}" "-DEXPECTED_CID=${_cid}"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/check_plugin_id.cmake"
    )
endforeach()

include(deluq.cmake) # DeluQ's own tests
