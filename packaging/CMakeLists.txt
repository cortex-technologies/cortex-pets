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

set(CPACK_GENERATOR DEB)
set(CPACK_PACKAGE_NAME cortex-pets)
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_PACKAGE_VENDOR "Cortex Technologies")
set(CPACK_PACKAGE_CONTACT "Cortex Technologies")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Desktop creatures that show what your coding agents do")
set(CPACK_DEBIAN_PACKAGE_DESCRIPTION
    "Small floating windows with a creature that plays while a coding agent works: a crab for Claude Code, a whale for Command Code (cmd). Subagents appear as smaller, lighter babies."
)
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_DEBIAN_PACKAGE_NAME cortex-pets)
set(CPACK_DEBIAN_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE amd64)
set(CPACK_DEBIAN_PACKAGE_SECTION utils)
set(CPACK_DEBIAN_PACKAGE_PRIORITY optional)
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "Cortex Technologies")
set(CPACK_DEBIAN_PACKAGE_DEPENDS "qt6-qpa-plugins")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_STRIP_FILES ON)

include(CPack)
