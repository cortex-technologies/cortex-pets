add_executable(test_text text_test.cpp)
target_link_libraries(test_text PRIVATE pets_core)
add_test(NAME text COMMAND test_text)

add_executable(test_tracker tracker_test.cpp)
target_link_libraries(test_tracker PRIVATE pets_core)
add_test(NAME tracker COMMAND test_tracker)
