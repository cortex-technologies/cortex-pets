configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cortex-pets.service"
    "${CMAKE_CURRENT_BINARY_DIR}/cortex-pets.service"
    @ONLY
)

install(
    FILES "${CMAKE_CURRENT_BINARY_DIR}/cortex-pets.service"
    DESTINATION lib/systemd/user
    PERMISSIONS OWNER_READ OWNER_WRITE GROUP_READ WORLD_READ
)

install(
    FILES "${CMAKE_CURRENT_SOURCE_DIR}/copyright"
    DESTINATION share/doc/cortex-pets
    PERMISSIONS OWNER_READ OWNER_WRITE GROUP_READ WORLD_READ
)
