project(test)

set(TEST_NAME ${PROJECT_NAME})
find_package(GTest CONFIG REQUIRED)

# add_subdirectory(xx)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
	add_test(NAME linux_hot_reload
		COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/hot_reload.sh"
			"$<TARGET_FILE:QHotReload-${QT_VERSION}-${QT_TOOLCHAIN_NAME}>")
	set_tests_properties(linux_hot_reload PROPERTIES TIMEOUT 40)
endif()
