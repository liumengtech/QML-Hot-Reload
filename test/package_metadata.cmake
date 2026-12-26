include("${CPACK_CONFIG}")
file(STRINGS "${BUILD_INFO}" version_line REGEX "^version=")
string(REGEX REPLACE "^version=" "" expected_version "${version_line}")
if(NOT CPACK_PACKAGE_VERSION STREQUAL expected_version
        OR NOT CPACK_PACKAGE_VERSION MATCHES "-dev$")
    message(FATAL_ERROR "Package version differs from development build identity")
endif()
set(expected_id "${CPACK_PACKAGE_NAME}-dev")
set(expected_display "${CPACK_PACKAGE_NAME} (${expected_version})")
if(NOT CPACK_PACKAGE_INSTALL_DIRECTORY STREQUAL expected_id
        OR NOT CPACK_PACKAGE_INSTALL_REGISTRY_KEY STREQUAL expected_id
        OR NOT CPACK_NSIS_DISPLAY_NAME STREQUAL expected_display
        OR NOT CPACK_NSIS_PACKAGE_NAME STREQUAL expected_display)
    message(FATAL_ERROR "Development installation identity is not isolated")
endif()
