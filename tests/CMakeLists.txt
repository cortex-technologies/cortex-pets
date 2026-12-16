add_executable(test_text text_test.cpp)
target_link_libraries(test_text PRIVATE pets_core)
add_test(NAME text COMMAND test_text)
