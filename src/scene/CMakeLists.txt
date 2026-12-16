add_library(pets_scene STATIC creature.cpp scene.cpp)
target_include_directories(pets_scene PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
