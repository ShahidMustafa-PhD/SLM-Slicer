# ========================================
# MARCSLM SUITE INSTALLER & DEPLOYMENT MODULE
# ========================================

cmake_minimum_required(VERSION 3.21)

if(NOT DEFINED MAIN_APP_TARGET)
    message(FATAL_ERROR "MAIN_APP_TARGET must be set by parent before adding installer directory")
endif()

message(STATUS "=========== INSTALLER MODULE LOADED ===========")
message(STATUS "Main app target: ${MAIN_APP_TARGET}")
message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")
message(STATUS "Install prefix: ${CMAKE_INSTALL_PREFIX}")

# 1. Harvest MSVC C/C++ runtime redistributable DLLs (vcruntime140*.dll, msvcp140*.dll, concrt140.dll)
#    into bin/ so remote Windows PCs without Visual Studio installed run out-of-the-box.
set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION "bin")
set(CMAKE_INSTALL_UCRT_LIBRARIES FALSE)
include(InstallRequiredSystemLibraries)

if(MSVC AND NOT CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS)
    # Fallback search for VS 2022 / VS 18 Redist folder when InstallRequiredSystemLibraries misses newer toolsets
    if(DEFINED CMAKE_CXX_COMPILER)
        get_filename_component(_cl_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
        get_filename_component(_vc_tools_root "${_cl_dir}/../../../../../../Redist/MSVC" ABSOLUTE)
        if(EXISTS "${_vc_tools_root}")
            file(GLOB _msvc_crt_dlls
                "${_vc_tools_root}/*/x64/Microsoft.VC*.CRT/vcruntime140*.dll"
                "${_vc_tools_root}/*/x64/Microsoft.VC*.CRT/msvcp140*.dll"
                "${_vc_tools_root}/*/x64/Microsoft.VC*.CRT/concrt140*.dll"
            )
            if(_msvc_crt_dlls)
                list(REMOVE_DUPLICATES _msvc_crt_dlls)
                install(FILES ${_msvc_crt_dlls} DESTINATION "bin" COMPONENT Runtime)
                message(STATUS "Bundling MSVC CRT runtime DLLs from: ${_vc_tools_root}")
            endif()
        endif()
    endif()
endif()

# 2. Deploy Qt6 runtime DLLs, Qt plugins, and qt.conf across all suite executables/DLLs
function(install_runtime_dependencies)
    set(options "")
    set(oneValueArgs TARGET DESTINATION QT_ROOT)
    set(multiValueArgs EXTRA_BINARIES)
    cmake_parse_arguments(ARG "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    install(FILES $<TARGET_RUNTIME_DLLS:${ARG_TARGET}>
        DESTINATION "${ARG_DESTINATION}"
        COMPONENT Runtime
    )

    # Emit qt.conf locking Qt plugin & prefix discovery strictly to bin/ (never C:\Qt)
    set(_qt_conf_file "${CMAKE_CURRENT_BINARY_DIR}/qt.conf")
    file(WRITE "${_qt_conf_file}" "[Paths]\nPrefix = .\nPlugins = .\n")
    install(FILES "${_qt_conf_file}"
        DESTINATION "${ARG_DESTINATION}"
        COMPONENT Runtime
    )

    set(_windeployqt "${ARG_QT_ROOT}/bin/windeployqt.exe")
    if(EXISTS "${_windeployqt}")
        set(_extra_bins_joined "${ARG_EXTRA_BINARIES}")
        install(CODE "
            set(_deploy_dir \"\${CMAKE_INSTALL_PREFIX}/${ARG_DESTINATION}\")
            set(_bins \"\${_deploy_dir}/${ARG_TARGET}.exe\")
            foreach(_eb IN ITEMS ${_extra_bins_joined})
                if(EXISTS \"\${_deploy_dir}/\${_eb}\")
                    list(APPEND _bins \"\${_deploy_dir}/\${_eb}\")
                endif()
            endforeach()
            if(\"\${CMAKE_INSTALL_CONFIG_NAME}\" STREQUAL \"Debug\")
                set(_qt_cfg \"--debug\")
            else()
                set(_qt_cfg \"--release\")
            endif()
            message(STATUS \"Running windeployqt (\${_qt_cfg}) on suite binaries: \${_bins}\")
            execute_process(
                COMMAND \"${_windeployqt}\"
                    --dir \"\${_deploy_dir}\"
                    --no-translations
                    --no-system-d3d-compiler
                    --no-opengl-sw
                    \${_qt_cfg}
                    \${_bins}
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
# CPACK PORTABLE ARCHIVE CONFIGURATION
# ========================================
set(CPACK_GENERATOR "ZIP")
set(CPACK_PACKAGE_NAME "MarcSLM_Suite")
set(CPACK_PACKAGE_VENDOR "Shahid Mustafa")
set(CPACK_PACKAGE_VERSION "4.1.0")
set(CPACK_PACKAGE_VERSION_MAJOR "4")
set(CPACK_PACKAGE_VERSION_MINOR "1")
set(CPACK_PACKAGE_VERSION_PATCH "0")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "MarcSLM DMLS Slicer & Machine Control Suite")
set(CPACK_PACKAGE_FILE_NAME "MarcSLM_Suite-4.1.0-win64")

include(CPack)
