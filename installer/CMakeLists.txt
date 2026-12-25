# ========================================
# INSTALLER HELPER MODULE & CPACK SETTINGS
# ========================================
# Note: Provides reusable deployment helpers called by the root CMakeLists.txt
# so there is a single, non-conflicting installation layout.

cmake_minimum_required(VERSION 3.21)

if(NOT DEFINED MAIN_APP_TARGET)
    message(FATAL_ERROR "MAIN_APP_TARGET must be set by parent before adding installer directory")
endif()

message(STATUS "=========== INSTALLER MODULE LOADED ===========")
message(STATUS "Main app target: ${MAIN_APP_TARGET}")
message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")
message(STATUS "Install prefix: ${CMAKE_INSTALL_PREFIX}")

# Deploy exact Qt6 runtime DLLs & plugins for the installed executable via windeployqt,
# plus any shared target runtime DLLs (e.g., if VTK is built as shared libraries).
function(install_runtime_dependencies)
    set(options "")
    set(oneValueArgs TARGET DESTINATION QT_ROOT)
    set(multiValueArgs "")
    cmake_parse_arguments(ARG "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    # Install any CMake-tracked shared library runtime DLLs (expands to empty when VTK is static)
    install(FILES $<TARGET_RUNTIME_DLLS:${ARG_TARGET}>
        DESTINATION "${ARG_DESTINATION}"
        COMPONENT Runtime
    )

    set(_windeployqt "${ARG_QT_ROOT}/bin/windeployqt.exe")
    if(EXISTS "${_windeployqt}")
        install(CODE "
            set(_exe \"\${CMAKE_INSTALL_PREFIX}/${ARG_DESTINATION}/${ARG_TARGET}.exe\")
            set(_deploy_dir \"\${CMAKE_INSTALL_PREFIX}/${ARG_DESTINATION}\")
            if(\"\${CMAKE_INSTALL_CONFIG_NAME}\" STREQUAL \"Debug\")
                set(_qt_cfg \"--debug\")
            else()
                set(_qt_cfg \"--release\")
            endif()
            message(STATUS \"Running windeployqt (\${_qt_cfg}) on \${_exe}\")
            execute_process(
                COMMAND \"${_windeployqt}\"
                    --dir \"\${_deploy_dir}\"
                    --no-translations
                    --no-system-d3d-compiler
                    --no-opengl-sw
                    \${_qt_cfg}
                    \"\${_exe}\"
                RESULT_VARIABLE _wd_res
            )
            if(NOT _wd_res EQUAL 0)
                message(WARNING \"windeployqt returned non-zero exit code: \${_wd_res}\")
            endif()
        " COMPONENT Runtime)
    else()
        message(WARNING "windeployqt.exe not found at ${_windeployqt}")
    endif()
endfunction()

# ========================================
# CPACK CONFIGURATION (Optional)
# ========================================
set(CPACK_GENERATOR "ZIP")
set(CPACK_PACKAGE_NAME "MarcSLM")
set(CPACK_PACKAGE_VENDOR "Marc Inc.")
set(CPACK_PACKAGE_VERSION "1.0.0")
set(CPACK_PACKAGE_VERSION_MAJOR "1")
set(CPACK_PACKAGE_VERSION_MINOR "0")
set(CPACK_PACKAGE_VERSION_PATCH "0")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "MarcSLM Qt Application (${CMAKE_BUILD_TYPE} Build)")
set(CPACK_PACKAGE_FILE_NAME "MarcSLM-1.0.0-${CMAKE_BUILD_TYPE}")

include(CPack)
