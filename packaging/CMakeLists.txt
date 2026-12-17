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

configure_file("${CMAKE_CURRENT_SOURCE_DIR}/cortex-pets.1" "${CMAKE_CURRENT_BINARY_DIR}/cortex-pets.1" @ONLY)

find_program(GZIP_EXECUTABLE gzip REQUIRED)

add_custom_command(
    OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/cortex-pets.1.gz"
    COMMAND
        sh -c "exec \"$1\" -9n -c \"$2\" > \"$3\"" sh "${GZIP_EXECUTABLE}" "${CMAKE_CURRENT_BINARY_DIR}/cortex-pets.1"
        "${CMAKE_CURRENT_BINARY_DIR}/cortex-pets.1.gz"
    DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/cortex-pets.1"
    VERBATIM
)

add_custom_target(cortex-pets-man ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/cortex-pets.1.gz")

install(
    FILES "${CMAKE_CURRENT_BINARY_DIR}/cortex-pets.1.gz"
    DESTINATION share/man/man1
    PERMISSIONS OWNER_READ OWNER_WRITE GROUP_READ WORLD_READ
)

install(
    FILES "${CMAKE_CURRENT_SOURCE_DIR}/completions/cortex-pets.bash"
    DESTINATION share/bash-completion/completions
    RENAME cortex-pets
    PERMISSIONS OWNER_READ OWNER_WRITE GROUP_READ WORLD_READ
)

install(
    FILES "${CMAKE_CURRENT_SOURCE_DIR}/completions/_cortex-pets"
    DESTINATION share/zsh/vendor-completions
    PERMISSIONS OWNER_READ OWNER_WRITE GROUP_READ WORLD_READ
)
