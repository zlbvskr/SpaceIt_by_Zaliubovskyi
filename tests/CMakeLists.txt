# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (c) 2026 Roman Zaliubovskyi

find_package(Threads REQUIRED)

function(spaceit_test_binary target)
    add_executable(${target} ${ARGN})
    target_link_libraries(${target} PRIVATE spaceit_dsp Threads::Threads)
endfunction()

add_library(spaceit_reference STATIC ../tools/reference/DspReference.cpp)
target_include_directories(spaceit_reference PUBLIC ../tools)

spaceit_test_binary(spaceit_detector_tests DetectorTests.cpp)
target_link_libraries(spaceit_detector_tests PRIVATE spaceit_reference)
add_test(NAME detector_band_levels COMMAND spaceit_detector_tests levels)

spaceit_test_binary(spaceit_detection_slope_tests DetectionSlopeTests.cpp)
add_test(NAME key_filter_slopes COMMAND spaceit_detection_slope_tests
    "${CMAKE_CURRENT_SOURCE_DIR}/data/detection-slope-golden.csv")

spaceit_test_binary(spaceit_cut_tests CutTests.cpp)
target_link_libraries(spaceit_cut_tests PRIVATE spaceit_reference)
add_test(NAME attenuation_frequency_response COMMAND spaceit_cut_tests fixed_response)
add_test(NAME attenuation_attack_and_release COMMAND spaceit_cut_tests kick)
add_test(NAME attenuation_block_partition COMMAND spaceit_cut_tests event_timeline_partition_parity)

spaceit_test_binary(spaceit_engine_tests EngineTests.cpp)
add_test(NAME settled_neutral_bit_identity COMMAND spaceit_engine_tests pass_through_bits)

spaceit_test_binary(spaceit_mode_tests ModeTests.cpp)
add_test(NAME stereo_attenuation COMMAND spaceit_mode_tests stereo)
add_test(NAME freeze_capture COMMAND spaceit_mode_tests freeze)

spaceit_test_binary(spaceit_state_tests StateTests.cpp)
add_test(NAME session_schema_migration COMMAND spaceit_state_tests schema)

if(SPACEIT_BUILD_PLUGIN)
    spaceit_test_binary(spaceit_release_contract_tests ReleaseContractTests.cpp)
    target_link_libraries(spaceit_release_contract_tests PRIVATE SpaceIt)
    add_test(NAME plugin_parameters COMMAND spaceit_release_contract_tests parameters)
    foreach(state IN ITEMS default drawer bypass)
        add_test(NAME editor_snapshot_${state} COMMAND spaceit_release_contract_tests
            ${state} "${CMAKE_CURRENT_BINARY_DIR}/snapshot-${state}.png")
    endforeach()

    spaceit_test_binary(spaceit_plugin_state_tests ProcessorTests.cpp)
    target_link_libraries(spaceit_plugin_state_tests PRIVATE SpaceIt)
    add_test(NAME plugin_state_round_trip COMMAND spaceit_plugin_state_tests state)
    add_test(NAME editor_open_close COMMAND spaceit_plugin_state_tests editor)

    spaceit_test_binary(spaceit_realtime_processor_tests RealtimeProcessorTests.cpp CallbackAllocationGuard.cpp)
    target_link_libraries(spaceit_realtime_processor_tests PRIVATE SpaceIt)
    add_test(NAME plugin_callback_allocations COMMAND spaceit_realtime_processor_tests allocations)
endif()
