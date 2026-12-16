add_library(
    pets_view
    STATIC
    snapshot.cpp
    pages.cpp
    labels.cpp
    swipe.cpp
    demo_script.cpp
)
target_include_directories(pets_view PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(pets_view PUBLIC pets_core)
