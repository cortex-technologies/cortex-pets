set(WINDOW_SOURCES
    layout.hpp
    creature_painter.hpp
    creature_painter.cpp
    scene_painter.hpp
    scene_painter.cpp
    card_painter.hpp
    card_painter.cpp
    stage.hpp
    stage.cpp
    screenshots.hpp
    screenshots.cpp
    position_store.hpp
    position_store.cpp
    screen_lock.hpp
    screen_lock.cpp
    daemon_client.hpp
    daemon_client.cpp
    pet_window.hpp
    pet_window.cpp
    app.hpp
    app.cpp
)

add_library(pets_window STATIC ${WINDOW_SOURCES})
set_target_properties(pets_window PROPERTIES AUTOMOC ON)
target_include_directories(pets_window PUBLIC "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(
    pets_window
    PUBLIC pets_core pets_scene pets_view Qt6::Widgets Qt6::DBus
)

add_executable(cortex-pets-window main.cpp)
target_link_libraries(cortex-pets-window PRIVATE pets_window)

install(TARGETS cortex-pets-window RUNTIME DESTINATION "${CMAKE_INSTALL_LIBEXECDIR}/cortex-pets")
