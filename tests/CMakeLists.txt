add_executable(test_scene scene_test.cpp)
target_link_libraries(test_scene PRIVATE pets_scene)
add_test(NAME scene COMMAND test_scene)

add_executable(test_snapshot snapshot_test.cpp)
target_link_libraries(test_snapshot PRIVATE pets_view)
add_test(NAME snapshot COMMAND test_snapshot)

add_executable(test_pages pages_test.cpp)
target_link_libraries(test_pages PRIVATE pets_view)
add_test(NAME pages COMMAND test_pages)

add_executable(test_labels labels_test.cpp)
target_link_libraries(test_labels PRIVATE pets_view)
add_test(NAME labels COMMAND test_labels)

add_executable(test_swipe swipe_test.cpp)
target_link_libraries(test_swipe PRIVATE pets_view)
add_test(NAME swipe COMMAND test_swipe)

add_executable(test_demo_script demo_script_test.cpp)
target_link_libraries(test_demo_script PRIVATE pets_view)
add_test(NAME demo_script COMMAND test_demo_script)

add_executable(test_text text_test.cpp)
target_link_libraries(test_text PRIVATE pets_core)
add_test(NAME text COMMAND test_text)

add_executable(test_process process_test.cpp)
target_link_libraries(test_process PRIVATE pets_core)
add_test(NAME process COMMAND test_process)

add_executable(test_setup setup_test.cpp)
target_link_libraries(test_setup PRIVATE pets_core)
add_test(NAME setup COMMAND test_setup)

add_executable(test_transcript transcript_test.cpp)
target_link_libraries(test_transcript PRIVATE pets_core)
add_test(NAME transcript COMMAND test_transcript)

add_executable(test_tracker tracker_test.cpp)
target_link_libraries(test_tracker PRIVATE pets_core)
add_test(NAME tracker COMMAND test_tracker)

add_executable(test_window window_test.cpp)
target_link_libraries(test_window PRIVATE pets_window)
add_test(NAME window COMMAND test_window)
foreach(scale 1.25 1.5 2)
    add_test(NAME window_scale_${scale} COMMAND test_window)
    set_tests_properties(
        window_scale_${scale}
        PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_SCALE_FACTOR=${scale}"
    )
endforeach()
set_tests_properties(
    window
    PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent"
)

add_test(NAME e2e COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/e2e.py $<TARGET_FILE:cortex-pets>)
set_tests_properties(e2e PROPERTIES TIMEOUT 120)

add_test(
    NAME window_e2e
    COMMAND
        python3 ${CMAKE_CURRENT_SOURCE_DIR}/window_e2e.py $<TARGET_FILE:cortex-pets> $<TARGET_FILE:cortex-pets-window>
)
set_tests_properties(window_e2e PROPERTIES TIMEOUT 90 SKIP_RETURN_CODE 77)

find_program(NODE_EXECUTABLE node)
if(NODE_EXECUTABLE)
    add_test(NAME mod COMMAND ${NODE_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/mod_test.mjs)
else()
    add_test(NAME mod COMMAND python3 -c "import sys; sys.exit(77)")
endif()
set_tests_properties(mod PROPERTIES SKIP_RETURN_CODE 77)

add_test(
    NAME install
    COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/install_test.py ${CMAKE_COMMAND} ${CMAKE_BINARY_DIR} ${CMAKE_SOURCE_DIR}
)
