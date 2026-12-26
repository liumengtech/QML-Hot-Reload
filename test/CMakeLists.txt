project(test)

# Integration tests use the selected Qt SDK and its rcc, not GoogleTest.
add_executable(resource_reload_test resource_reload.cpp)
set_target_properties(resource_reload_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(resource_reload_test PRIVATE ${QT}::Core)
target_include_directories(resource_reload_test PRIVATE
    "${CMAKE_SOURCE_DIR}/src/QHotReload")
add_test(NAME resource_reload COMMAND resource_reload_test)
set_tests_properties(resource_reload PROPERTIES TIMEOUT 40 ENVIRONMENT "QT_FORCE_STDERR_LOGGING=1")

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
	add_test(NAME linux_hot_reload
		COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/hot_reload.sh"
			"$<TARGET_FILE:QHotReload-${QT_VERSION}-${QT_TOOLCHAIN_NAME}>")
	add_test(NAME invalid_save_recovery
        COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/invalid_save.sh"
            "$<TARGET_FILE:QHotReload-${QT_VERSION}-${QT_TOOLCHAIN_NAME}>")
    add_test(NAME qrc_dependency_reload
        COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/qrc_dependency_reload.sh"
            "$<TARGET_FILE:QHotReload-${QT_VERSION}-${QT_TOOLCHAIN_NAME}>")
    add_test(NAME watch_exclusions
        COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/watch_exclusions.sh"
            "$<TARGET_FILE:QHotReload-${QT_VERSION}-${QT_TOOLCHAIN_NAME}>")
    add_test(NAME named_module_reload
        COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/named_module_reload.sh"
            "$<TARGET_FILE:QHotReload-${QT_VERSION}-${QT_TOOLCHAIN_NAME}>")
    set_tests_properties(linux_hot_reload invalid_save_recovery qrc_dependency_reload watch_exclusions named_module_reload PROPERTIES TIMEOUT 60)
endif()

add_test(NAME build_info COMMAND "${CMAKE_COMMAND}"
    "-DPROGRAM=$<TARGET_FILE:QHotReload-${QT_VERSION}-${QT_TOOLCHAIN_NAME}>"
    "-DEXPECTED=${CMAKE_BINARY_DIR}/BUILD-INFO.txt"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/build_info.cmake")
set_tests_properties(build_info PROPERTIES TIMEOUT 15)

add_test(NAME cli_paths COMMAND "${CMAKE_COMMAND}"
    "-DPROGRAM=$<TARGET_FILE:QHotReload-${QT_VERSION}-${QT_TOOLCHAIN_NAME}>"
    "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/cli_paths.cmake")
set_tests_properties(cli_paths PROPERTIES TIMEOUT 60)

add_executable(preview_geometry_test preview_geometry.cpp)
set_target_properties(preview_geometry_test PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(preview_geometry_test PRIVATE ${QT}::Core ${QT}::Gui)
add_test(NAME preview_geometry COMMAND preview_geometry_test
    "$<TARGET_FILE:QHotReload-${QT_VERSION}-${QT_TOOLCHAIN_NAME}>")
set_tests_properties(preview_geometry PROPERTIES TIMEOUT 90)

add_test(NAME package_metadata COMMAND "${CMAKE_COMMAND}"
    "-DCPACK_CONFIG=${CMAKE_BINARY_DIR}/CPackConfig.cmake"
    "-DBUILD_INFO=${CMAKE_BINARY_DIR}/BUILD-INFO.txt"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/package_metadata.cmake")
