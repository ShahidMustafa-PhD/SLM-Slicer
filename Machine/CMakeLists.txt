cmake_minimum_required(VERSION 3.16)

# Detect standalone build vs integrated MarcSLM Suite superbuild
set(MARC_MACHINE_STANDALONE OFF)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(MARC_MACHINE_STANDALONE ON)
endif()

if(MARC_MACHINE_STANDALONE)
    if(MSVC OR (WIN32 AND CMAKE_CXX_COMPILER_ID STREQUAL "MSVC"))
        if(NOT DEFINED ENV{INCLUDE} OR NOT DEFINED ENV{LIB})
            message(WARNING "Visual Studio environment variables (INCLUDE/LIB) are not set.\n"
                            "When using Ninja, run CMake from an 'x64 Native Tools Command Prompt'.")
        endif()
    endif()
    project(MarcSLM_ControlSystem LANGUAGES CXX C)
else()
    enable_language(C)
endif()

# Enforce x64 build
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "MarcSLM Machine Control requires a 64-bit (x64) build.")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(MARCSLM_BUILD_MACHINE_EXTRAS
    "Build optional Machine utilities (Demo3, OPCUASimulator, OPCUAServer)"
    ${MARC_MACHINE_STANDALONE})

# vcpkg discovery fallback (does not override an existing toolchain or user prefix)
if(EXISTS "C:/vcpkg/installed/x64-windows")
    list(FIND CMAKE_PREFIX_PATH "C:/vcpkg/installed/x64-windows" _vcpkg_idx)
    if(_vcpkg_idx EQUAL -1)
        list(APPEND CMAKE_PREFIX_PATH "C:/vcpkg/installed/x64-windows")
    endif()
endif()

if(NOT DEFINED Qt6_DIR AND EXISTS "C:/Qt/6.9.3/msvc2022_64/lib/cmake/Qt6")
    set(Qt6_DIR "C:/Qt/6.9.3/msvc2022_64/lib/cmake/Qt6" CACHE PATH "Qt6 CMake config directory")
endif()

if(NOT TARGET Qt6::OpenGLWidgets)
    find_package(Qt6 REQUIRED COMPONENTS
        Core Gui Widgets Svg Xml SvgWidgets Concurrent OpenGL OpenGLWidgets Network)
elseif(NOT TARGET Qt6::Network)
    find_package(Qt6 REQUIRED COMPONENTS Network)
endif()

set(_machine_qt_targets
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Svg
    Qt6::Xml
    Qt6::SvgWidgets
    Qt6::Concurrent
    Qt6::OpenGL
    Qt6::OpenGLWidgets
    Qt6::Network
)

# ---------------------------
# VERSION CONFIGURATION
# ---------------------------
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/Version.cmake")
message(STATUS "${MARCSLM_PRODUCT_NAME} Version: ${MARCSLM_VERSION_FULL}")

# ---------------------------
# SCANLAB RTC5 LIBRARY & RUNTIME ASSETS
# ---------------------------
set(RTC5_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/RTC5 Files")
set(RTC5_LIB_DIR "${CMAKE_CURRENT_SOURCE_DIR}/RTC5 Files")
set(RTC5_LIBRARY "${RTC5_LIB_DIR}/RTC5DLLx64.lib")

if(NOT EXISTS "${RTC5_LIBRARY}")
    message(FATAL_ERROR "RTC5 64-bit import library not found at: ${RTC5_LIBRARY}")
endif()

set(RTC5_RUNTIME_FILES "")
foreach(_rtc_asset IN ITEMS
    "RTC5DLLx64.dll"
    "RTC5DLL.dll"
    "RTC5Dat.dat"
    "RTC5Out.out"
    "RTC5RBF.rbf"
    "RTC5DLL_551_VersionInfo.txt"
)
    if(EXISTS "${RTC5_LIB_DIR}/${_rtc_asset}")
        list(APPEND RTC5_RUNTIME_FILES "${RTC5_LIB_DIR}/${_rtc_asset}")
    endif()
endforeach()

# Unified runtime output directory (shared with MarcSLM.exe when integrated, or Machine/install standalone)
if(DEFINED MARCSLM_SUITE_RUNTIME_DIR AND NOT "${MARCSLM_SUITE_RUNTIME_DIR}" STREQUAL "")
    set(MACHINE_RUNTIME_DIR "${MARCSLM_SUITE_RUNTIME_DIR}")
else()
    set(MACHINE_RUNTIME_DIR "${CMAKE_CURRENT_SOURCE_DIR}/install")
endif()

# ---------------------------
# BUILD MARCCONTROL DLL (Core Machine Control + 3D Simulator + RTC5 + OPC UA)
# ---------------------------
add_library(MarcControl SHARED
    # DLL Entry Point
    launcher/MarcControlEntry.cpp
    launcher/MarcControl.h

    # Core UI
    launcher/mainwindow.cpp
    launcher/mainwindow.h
    launcher/ProjectManager.cpp
    launcher/ProjectManager.h
    launcher/RibbonBar.cpp
    launcher/RibbonBar.h
    launcher/RibbonIcons.cpp
    launcher/RibbonIcons.h
    launcher/SimViewport3D.cpp
    launcher/SimViewport3D.h
    launcher/SimTelemetryHud.cpp
    launcher/SimTelemetryHud.h
    launcher/ThermalLegendWidget.cpp
    launcher/ThermalLegendWidget.h

    # Controllers
    controllers/opccontroller.cpp
    controllers/opccontroller.h
    controllers/scannercontroller.cpp
    controllers/scannercontroller.h
    controllers/processcontroller.cpp
    controllers/processcontroller.h
    controllers/scanstreamingmanager.cpp
    controllers/scanstreamingmanager.h
    controllers/slm_worker_manager.cpp
    controllers/slm_worker_manager.h
    controllers/simulationmanager.cpp
    controllers/simulationmanager.h
    controllers/simlayercompiler.cpp
    controllers/simlayercompiler.h
    controllers/simplaybackcontroller.cpp
    controllers/simplaybackcontroller.h
    controllers/structuredlogbuffer.cpp
    controllers/structuredlogbuffer.h

    # I/O
    io/readSlices.cpp
    io/readSlices.h
    io/writeSVG.cpp
    io/writeSVG.h
    io/file2RTC.cpp
    io/file2RTC.h
    io/streamingmarcreader.cpp
    io/streamingmarcreader.h
    io/buildstyle.cpp
    io/buildstyle.h
    io/rtccommandblock.cpp
    io/rtccommandblock.h
    io/MarcFormatV2.cpp
    io/MarcFormatV2.hpp
    io/marcformatdispatch.cpp
    io/marcformatdispatch.h
    io/marcv2jobvalidator.cpp
    io/marcv2jobvalidator.h
    io/marcv2svg.cpp
    io/marcv2svg.h
    io/thermalsegmentpalette.h

    # OPC UA Client/Server Wrapper
    opcserver/opcserverua.cpp
    opcserver/opcserverua.h

    # SCANLAB RTC5 Scanner Driver Wrapper
    scanner/Scanner.cpp
    scanner/Scanner.h
    "${RTC5_INCLUDE_DIR}/RTC5expl.c"
)

target_compile_definitions(MarcControl PRIVATE
    MARCCONTROL_EXPORTS
    QT_NO_CONCEPTS
    _MBCS
    _CRT_SECURE_NO_WARNINGS
    NOMINMAX
    WIN32_LEAN_AND_MEAN
)

if(MSVC)
    target_compile_options(MarcControl PRIVATE /Zc:__cplusplus /permissive- /UUNICODE /U_UNICODE)
    target_link_options(MarcControl PRIVATE /ignore:4006 /ignore:4217)
endif()

set_target_properties(MarcControl PROPERTIES
    OUTPUT_NAME "MarcControl"
    PREFIX ""
    SUFFIX ".dll"
    RUNTIME_OUTPUT_DIRECTORY "${MACHINE_RUNTIME_DIR}"
    AUTOMOC ON
    AUTOUIC ON
    AUTORCC ON
)

find_package(nlohmann_json CONFIG REQUIRED)
find_package(open62541 CONFIG QUIET)
if(open62541_FOUND)
    message(STATUS "Machine Control: Found open62541 OPC UA runtime")
else()
    message(WARNING "Machine Control: open62541 not found; building without OPC UA library.")
endif()

target_link_libraries(MarcControl PRIVATE
    ${_machine_qt_targets}
    "${RTC5_LIBRARY}"
    nlohmann_json::nlohmann_json
)

if(open62541_FOUND)
    target_link_libraries(MarcControl PRIVATE open62541::open62541)
    target_compile_definitions(MarcControl PRIVATE MARCSLM_HAS_OPEN62541=1)
else()
    target_compile_definitions(MarcControl PRIVATE MARCSLM_HAS_OPEN62541=0)
endif()

target_include_directories(MarcControl PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/opcserver"
    "${CMAKE_CURRENT_SOURCE_DIR}/scanner"
    "${CMAKE_CURRENT_SOURCE_DIR}/controllers"
    "${CMAKE_CURRENT_SOURCE_DIR}/io"
    "${CMAKE_CURRENT_SOURCE_DIR}/launcher"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui"
    "${RTC5_INCLUDE_DIR}"
    "${CMAKE_CURRENT_BINARY_DIR}"
)

# ---------------------------
# BUILD MINIMAL HOST LAUNCHER (MarcSLM_Launcher.exe)
# ---------------------------
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    add_executable(MarcSLM_Launcher launcher/main.cpp)
else()
    add_executable(MarcSLM_Launcher WIN32 launcher/main.cpp)
endif()

target_link_libraries(MarcSLM_Launcher PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
)

target_include_directories(MarcSLM_Launcher PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
)

if(MSVC)
    target_compile_options(MarcSLM_Launcher PRIVATE /Zc:__cplusplus /permissive-)
    target_compile_definitions(MarcSLM_Launcher PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

set_target_properties(MarcSLM_Launcher PROPERTIES
    OUTPUT_NAME "MarcSLM_Launcher"
    RUNTIME_OUTPUT_DIRECTORY "${MACHINE_RUNTIME_DIR}"
    AUTOMOC ON
)

# ---------------------------
# POST-BUILD: STAGE RTC5 DLLs/FIRMWARE & OPEN62541 INTO DEV RUNTIME DIR
# ---------------------------
if(RTC5_RUNTIME_FILES)
    add_custom_command(TARGET MarcControl POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${RTC5_RUNTIME_FILES}
            "$<TARGET_FILE_DIR:MarcControl>"
        COMMENT "Staging SCANLAB RTC5 DLLs and DSP/FPGA firmware files alongside MarcControl.dll"
    )
endif()

if(open62541_FOUND)
    add_custom_command(TARGET MarcControl POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:open62541::open62541>"
            "$<TARGET_FILE_DIR:MarcControl>"
        COMMENT "Staging open62541 OPC UA runtime DLL alongside MarcControl.dll"
    )
endif()

# Deploy Qt6 runtime in standalone Machine builds (in integrated builds, root CMake runs windeployqt once for all targets)
if(WIN32 AND MARC_MACHINE_STANDALONE)
    set(_qt6_windeployqt "")
    if(TARGET Qt6::windeployqt)
        set(_qt6_windeployqt "$<TARGET_FILE:Qt6::windeployqt>")
    else()
        get_target_property(_qt6_qmake_exe Qt6::qmake IMPORTED_LOCATION)
        if(_qt6_qmake_exe)
            get_filename_component(_qt6_bin_dir "${_qt6_qmake_exe}" DIRECTORY)
            find_program(_qt6_windeployqt_bin NAMES windeployqt windeployqt6 HINTS "${_qt6_bin_dir}" NO_DEFAULT_PATH)
            if(_qt6_windeployqt_bin)
                set(_qt6_windeployqt "${_qt6_windeployqt_bin}")
            endif()
        endif()
    endif()

    if(_qt6_windeployqt)
        add_custom_command(TARGET MarcControl POST_BUILD
            COMMAND "${_qt6_windeployqt}"
                --no-translations
                --no-system-d3d-compiler
                --no-opengl-sw
                "$<IF:$<CONFIG:Debug>,--debug,--release>"
                --dir "$<TARGET_FILE_DIR:MarcControl>"
                "$<TARGET_FILE:MarcSLM_Launcher>"
                "$<TARGET_FILE:MarcControl>"
            COMMENT "Deploying Qt6 runtime DLLs and plugins for standalone Machine Control"
        )
    endif()
endif()

# ---------------------------
# INSTALL RULES (Stages into MarcSLM_Install/bin/)
# ---------------------------
install(TARGETS MarcSLM_Launcher MarcControl
    RUNTIME DESTINATION bin
    LIBRARY DESTINATION bin
    COMPONENT MachineControl
)

if(RTC5_RUNTIME_FILES)
    install(FILES ${RTC5_RUNTIME_FILES}
        DESTINATION bin
        COMPONENT MachineControl
    )
endif()

if(open62541_FOUND)
    install(FILES "$<TARGET_FILE:open62541::open62541>"
        DESTINATION bin
        COMPONENT MachineControl
    )
endif()

# ---------------------------
# OPTIONAL LAB / DIAGNOSTIC EXTRAS (Off by default in end-user suite)
# ---------------------------
if(MARCSLM_BUILD_MACHINE_EXTRAS)
    add_executable(Demo3
        scanner/Demo3.cpp
        "${RTC5_INCLUDE_DIR}/RTC5expl.c"
    )
    set_target_properties(Demo3 PROPERTIES
        OUTPUT_NAME "Demo3"
        RUNTIME_OUTPUT_DIRECTORY "${MACHINE_RUNTIME_DIR}"
        AUTOMOC OFF
        AUTOUIC OFF
        AUTORCC OFF
    )
    target_include_directories(Demo3 PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/scanner"
        "${RTC5_INCLUDE_DIR}"
    )
    target_link_libraries(Demo3 PRIVATE "${RTC5_LIBRARY}")
    if(MSVC)
        target_compile_options(Demo3 PRIVATE /permissive)
        target_compile_definitions(Demo3 PRIVATE _CRT_NONSTDC_NO_DEPRECATE _CRT_SECURE_NO_WARNINGS)
    endif()

    add_subdirectory(OPCUASimulator)
    add_subdirectory(OPCUAServer)
endif()
