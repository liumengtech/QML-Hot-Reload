# Record the source identity at configure time; reconfigure after a checkout.
set(QHR_BUILD_VERSION "${CMAKE_PROJECT_VERSION}-dev")
set(QHR_COMMIT "unknown")
set(QHR_SOURCE_STATE "unknown")
find_package(Git QUIET)
if(Git_FOUND)
    execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse HEAD
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        OUTPUT_VARIABLE source_commit OUTPUT_STRIP_TRAILING_WHITESPACE
        RESULT_VARIABLE git_result ERROR_QUIET)
    if(git_result EQUAL 0 AND source_commit MATCHES "^[0-9a-f]+$")
        set(QHR_COMMIT "${source_commit}")
        execute_process(COMMAND "${GIT_EXECUTABLE}" status --porcelain
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
            OUTPUT_VARIABLE git_status RESULT_VARIABLE status_result ERROR_QUIET)
        if(status_result EQUAL 0)
            if(git_status STREQUAL "")
                set(QHR_SOURCE_STATE "clean")
            else()
                set(QHR_SOURCE_STATE "dirty")
                message(STATUS "Build source has local changes:\n${git_status}")
            endif()
        endif()
    endif()
endif()
string(SUBSTRING "${QHR_COMMIT}" 0 12 QHR_COMMIT_SHORT)
set(QHR_PLATFORM "${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}")
set(QHR_PACKAGE_ID "QHotReload-${QHR_BUILD_VERSION}-Qt${QT_VERSION}-${QHR_PLATFORM}-${CMAKE_BUILD_TYPE}-${QHR_COMMIT_SHORT}-${QHR_SOURCE_STATE}")
configure_file("${CMAKE_SOURCE_DIR}/cmake/include/top/config/build_info.h.in"
    "${TOP_BINARY_INCLUDE}/QHotReload/config/build_info.h" @ONLY)
configure_file("${CMAKE_SOURCE_DIR}/cmake/BUILD-INFO.txt.in"
    "${CMAKE_BINARY_DIR}/BUILD-INFO.txt" @ONLY NEWLINE_STYLE LF)
install(FILES "${CMAKE_BINARY_DIR}/BUILD-INFO.txt" DESTINATION .)
