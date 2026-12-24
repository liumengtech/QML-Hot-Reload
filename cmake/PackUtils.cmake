if(WIN32)
	# Use deployment tools from the same Qt SDK that qmake selected, not
	# whichever tool happens to appear first in another SDK on PATH.
	execute_process(COMMAND qmake -query QT_INSTALL_BINS
		OUTPUT_VARIABLE QT_BIN_PATH
		OUTPUT_STRIP_TRAILING_WHITESPACE
		RESULT_VARIABLE QT_BIN_RESULT)
	if(NOT QT_BIN_RESULT EQUAL 0 OR NOT IS_DIRECTORY "${QT_BIN_PATH}")
		message(FATAL_ERROR "Unable to locate selected Qt SDK bin directory")
	endif()
	find_program(WINDEPLOYQT NAMES windeployqt.exe HINTS "${QT_BIN_PATH}" NO_DEFAULT_PATH REQUIRED)

	function(DEPLOYQT TARGET_NAME INSTALL_DIR)
		set(deploy_dir "${CMAKE_BINARY_DIR}/deploy/${TARGET_NAME}")
		set(log_dir "${CMAKE_BINARY_DIR}/deploy")
		# Preserve the full installed SDK QML module coverage of the existing
		# preview tool. Create the staging and log directories before launch;
		# quote every install-time path for SDKs and checkouts with spaces.
		install(CODE "
			file(REMOVE_RECURSE \"${deploy_dir}\")
			file(MAKE_DIRECTORY \"${deploy_dir}\")
			message(STATUS \"[DEPLOYQT] ${TARGET_NAME}\")
			execute_process(COMMAND \"${WINDEPLOYQT}\"
				--qmldir \"${QT_BIN_PATH}/../qml\"
				--dir \"${deploy_dir}\"
				\"$<TARGET_FILE:${TARGET_NAME}>\"
				WORKING_DIRECTORY \"${EXECUTABLE_OUTPUT_PATH}\"
				OUTPUT_FILE \"${log_dir}/${TARGET_NAME}.out.log\"
				ERROR_FILE \"${log_dir}/${TARGET_NAME}.err.log\"
				RESULT_VARIABLE RETURN_CODE)
			if(NOT RETURN_CODE EQUAL 0)
				message(FATAL_ERROR \"windeployqt.exe Return Code: \${RETURN_CODE}; see ${log_dir}/${TARGET_NAME}.err.log\")
			endif()
			# Qt 5 windeployqt emits QML modules directly below --dir,
			# while the SDK module installation and Qt 6 use bin/qml.
			# Merge discovered modules into one canonical import tree to
			# prevent loading the same protected module/plugin twice.
			file(GLOB sdk_modules LIST_DIRECTORIES true \"${QT_BIN_PATH}/../qml/*\")
			foreach(module IN LISTS sdk_modules)
				if(IS_DIRECTORY \"\${module}\")
					get_filename_component(module_name \"\${module}\" NAME)
					set(staged_module \"${deploy_dir}/\${module_name}\")
					if(IS_DIRECTORY \"\${staged_module}\" AND NOT module_name STREQUAL \"qml\")
						file(COPY \"\${staged_module}\" DESTINATION \"${deploy_dir}/qml\")
						file(REMOVE_RECURSE \"\${staged_module}\")
					endif()
				endif()
			endforeach()
		")
		install(DIRECTORY "${deploy_dir}/"
			DESTINATION "${INSTALL_DIR}"
			FILES_MATCHING
			PATTERN "*"
			PATTERN "vc_redist.*.exe" EXCLUDE
			PATTERN "objects-*" EXCLUDE
			PATTERN "*.obj" EXCLUDE
		)
	endfunction()
elseif(UNIX)
	find_program(LINUXDEPLOY LinuxDeploy.sh HINTS "${CMAKE_SOURCE_DIR}/script/linux")
	function(DEPLOYLINUX TARGET_NAME INSTALL_DIR)
		install(CODE
			"
			message(\"[DEPLOYLINUX] ${TARGET_NAME}\")
			execute_process(COMMAND ${LINUXDEPLOY}
				${TARGET_NAME} ../deploy/${TARGET_NAME}
				WORKING_DIRECTORY ${EXECUTABLE_OUTPUT_PATH}
				OUTPUT_FILE ../deploy/${TARGET_NAME}.out.log
				ERROR_FILE ../deploy/${TARGET_NAME}.err.log
				RESULT_VARIABLE RETURN_CODE
			)
			if(NOT RETURN_CODE EQUAL 0)
				message(FATAL_ERROR \"LinuxDeploy.sh Return Code: \${RETURN_CODE}\")
			endif()
			"
		)
		install(DIRECTORY ${EXECUTABLE_OUTPUT_PATH}/../deploy/${TARGET_NAME}/ DESTINATION ${INSTALL_DIR})
	endfunction()

	find_program(LINUXDEPLOYQT linuxdeployqt)
	find_path(QT_BIN_PATH qmake)
	function(DEPLOYQT TARGET_NAME INSTALL_DIR)
		install(CODE
			"
			file(COPY ${EXECUTABLE_OUTPUT_PATH}/${TARGET_NAME} DESTINATION ${EXECUTABLE_OUTPUT_PATH}/../deploy/${TARGET_NAME})
			message(\"[DEPLOYQT] ${TARGET_NAME}\")
			execute_process(COMMAND ${LINUXDEPLOYQT}
				${TARGET_NAME}
				-qmake=${QT_BIN_PATH}/qmake
				-qmldir=${QT_BIN_PATH}/../qml
				WORKING_DIRECTORY ${EXECUTABLE_OUTPUT_PATH}/../deploy/${TARGET_NAME}
				OUTPUT_FILE ../deploy/${TARGET_NAME}.out.log
				ERROR_FILE ../deploy/${TARGET_NAME}.err.log
				RESULT_VARIABLE RETURN_CODE
			)
			file(REMOVE ${EXECUTABLE_OUTPUT_PATH}/../deploy/${TARGET_NAME}/${TARGET_NAME})
			if(NOT RETURN_CODE EQUAL 0)
				message(FATAL_ERROR \"linuxdeployqt Return Code: \${RETURN_CODE}\")
			endif()
			"
		)
		install(DIRECTORY ${EXECUTABLE_OUTPUT_PATH}/../deploy/${TARGET_NAME}/ DESTINATION ${INSTALL_DIR})
	endfunction()

	function(LINK_FILE FILE_NAME LINK_FILE_NAME)
		install(CODE
			"
			execute_process(COMMAND ${CMAKE_COMMAND} -E create_symlink
				${FILE_NAME} ${LINK_FILE_NAME}
				WORKING_DIRECTORY ${EXECUTABLE_OUTPUT_PATH}
			)
			"
		)
	endfunction()

	function(INSTALL_TARGET_START_SCRIPT TARGET_NAME)
		install(FILES "${CMAKE_SOURCE_DIR}/script/linux/LinuxRelease.sh"
			DESTINATION bin
			PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE
			RENAME ${TARGET_NAME}.sh
		)
	endfunction()

	function(INSTALL_TARGET_PROTECT_SCRIPT TARGET_NAME)
		install(FILES "${CMAKE_SOURCE_DIR}/script/linux/iprotectyou.sh"
			DESTINATION bin
			PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE
			RENAME ${TARGET_NAME}.sh
		)
	endfunction()
endif()
