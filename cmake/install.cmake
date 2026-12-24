include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

set(CSVREADER_INSTALL_CMAKEDIR "${CMAKE_INSTALL_DATADIR}/cmake/csvreader"
    CACHE STRING "Where to install the csvreader CMake package files")

install(TARGETS csvreader
    EXPORT csvreaderTargets
    FILE_SET HEADERS
)

install(EXPORT csvreaderTargets
    NAMESPACE csvreader::
    DESTINATION "${CSVREADER_INSTALL_CMAKEDIR}"
)

configure_package_config_file(
    "${PROJECT_SOURCE_DIR}/cmake/csvreaderConfig.cmake.in"
    "${PROJECT_BINARY_DIR}/csvreaderConfig.cmake"
    INSTALL_DESTINATION "${CSVREADER_INSTALL_CMAKEDIR}"
)

write_basic_package_version_file(
    "${PROJECT_BINARY_DIR}/csvreaderConfigVersion.cmake"
    COMPATIBILITY SameMajorVersion
    ARCH_INDEPENDENT
)

install(FILES
    "${PROJECT_BINARY_DIR}/csvreaderConfig.cmake"
    "${PROJECT_BINARY_DIR}/csvreaderConfigVersion.cmake"
    DESTINATION "${CSVREADER_INSTALL_CMAKEDIR}"
)

install(FILES "${PROJECT_SOURCE_DIR}/LICENSE"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/csvreader"
)
