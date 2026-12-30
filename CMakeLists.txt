cmake_minimum_required(VERSION 3.28)
project(MarcSLM VERSION 1.0 LANGUAGES CXX)

include(CTest)

# Fast inner loop: build only the dependency-free core library and its unit tests
# (no Qt / VTK required).  Use preset "core-tests".
option(MARC_CORE_ONLY "Build only MarcCore and unit tests" OFF)
if(MARC_CORE_ONLY)
  set(CMAKE_CXX_STANDARD 17)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  add_subdirectory(core)
  if(BUILD_TESTING)
    add_executable(TransformMathTests tests/TransformMathTests.cpp)
    target_link_libraries(TransformMathTests PRIVATE MarcCore)
    add_test(NAME TransformMathParity COMMAND TransformMathTests)

    add_executable(BuildConfigTests tests/BuildConfigTests.cpp)
    target_link_libraries(BuildConfigTests PRIVATE MarcCore)
    add_test(NAME BuildConfigSchemaAndJsonc COMMAND BuildConfigTests)

    add_executable(SvgLayerTests tests/SvgLayerTests.cpp)
    target_link_libraries(SvgLayerTests PRIVATE MarcCore)
    add_test(NAME SvgLayerAndWireframe COMMAND SvgLayerTests)

    add_executable(MeshIoContractTests tests/MeshIoContractTests.cpp)
    target_link_libraries(MeshIoContractTests PRIVATE MarcCore)
    add_test(NAME MeshIoContractAndV3Batch COMMAND MeshIoContractTests)
  endif()
  return()
endif()

# Compiler cache (optional): speeds up rebuilds when ccache is installed
find_program(CCACHE_PROGRAM ccache)
if(CCACHE_PROGRAM)
  set(CMAKE_CXX_COMPILER_LAUNCHER "${CCACHE_PROGRAM}")
  message(STATUS "ccache enabled: ${CCACHE_PROGRAM}")
endif()

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# C++17 Standard
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Set build type to Release by default
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")

# Set default install prefix to MarcSLM_Install in project root
if(CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
  set(CMAKE_INSTALL_PREFIX "${CMAKE_CURRENT_SOURCE_DIR}/MarcSLM_Install" CACHE PATH "Install prefix" FORCE)
endif()
message(STATUS "Install prefix: ${CMAKE_INSTALL_PREFIX}")

option(MARCSLM_BUILD_MACHINE "Build integrated Machine Control suite (MarcSLM_Launcher + MarcControl.dll)" ON)

# Optional vcpkg discovery fallback for Machine Control (nlohmann_json, open62541)
if(MARCSLM_BUILD_MACHINE AND EXISTS "C:/vcpkg/installed/x64-windows")
  list(FIND CMAKE_PREFIX_PATH "C:/vcpkg/installed/x64-windows" _root_vcpkg_idx)
  if(_root_vcpkg_idx EQUAL -1)
    list(APPEND CMAKE_PREFIX_PATH "C:/vcpkg/installed/x64-windows")
  endif()
endif()

set(CMAKE_VERBOSE_MAKEFILE OFF)

# ========================================
# QT CONFIGURATION
# ========================================

# Qt helpers
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_WIN32_EXECUTABLE TRUE)

set(Qt6_DIR "C:/Qt/6.9.3/msvc2022_64/lib/cmake/Qt6" CACHE PATH "Qt6 CMake config directory")
# Find Qt6
find_package(Qt6 REQUIRED COMPONENTS
  Core Gui Widgets Svg Xml SvgWidgets Concurrent Network OpenGL OpenGLWidgets
)

if(NOT VTK_DIR OR NOT EXISTS "${VTK_DIR}")
  set(VTK_DIR "C:/src/vtk-build/lib/cmake/vtk-9.5" CACHE PATH "Path to static VTK CMake config directory" FORCE)
endif()

# Find Static VTK (all modules directly included by MarcSLM / MarcInfrastructure
# plus required object-factory implementation modules for static linking)
find_package(VTK REQUIRED COMPONENTS
  CommonCore
  CommonDataModel
  CommonTransforms
  FiltersCore
  FiltersGeneral
  FiltersSources
  IOGeometry
  RenderingCore
  RenderingOpenGL2
  RenderingFreeType
  RenderingUI
  RenderingAnnotation
  InteractionStyle
  InteractionWidgets
  GUISupportQt
)

# Enforce static VTK linking so zero vtk*.dll files are required at runtime
foreach(_vtk_target IN LISTS VTK_LIBRARIES)
  if(TARGET ${_vtk_target})
    get_target_property(_vtk_target_type ${_vtk_target} TYPE)
    if(_vtk_target_type STREQUAL "SHARED_LIBRARY")
      message(FATAL_ERROR
        "VTK target '${_vtk_target}' is a SHARED_LIBRARY (${VTK_DIR}). "
        "MarcSLM requires a STATIC VTK build (BUILD_SHARED_LIBS=OFF) so no vtk*.dll dependencies exist at runtime."
      )
    endif()
  endif()
endforeach()
message(STATUS "Verified static VTK linkage (${VTK_DIR}): 0 vtk*.dll runtime dependencies")

# ========================================
# NEW ARCHITECTURE: Clean Layered Design
# ========================================

add_subdirectory(core)
add_subdirectory(infrastructure)
add_subdirectory(presentation)

# ========================================
# EXISTING UI CODE (Legacy - To Be Refactored)
# ========================================

# =========================
# EXISTING UI CODE
# =========================
set(LIBDIRQT ${CMAKE_CURRENT_SOURCE_DIR}/marc_qtsrc)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/MarcSLM)

if(MARCSLM_BUILD_MACHINE)
    set(MARCSLM_SUITE_RUNTIME_DIR "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
    add_subdirectory(Machine)
endif()

set(UI_FILES)
set(SRC_FILES
    ${LIBDIRQT}/Main.cpp
    ${LIBDIRQT}/mainwindow.cpp
    ${LIBDIRQT}/ConfigDialog.cpp
    ${LIBDIRQT}/StlLoader.cpp
    ${LIBDIRQT}/OrientationOptimizer.cpp
    ${LIBDIRQT}/OrientationOptimizerInterface.cpp
)

set(HDR_FILES
    ${LIBDIRQT}/mainwindow.h
    ${LIBDIRQT}/ConfigDialog.h
    ${LIBDIRQT}/StlLoader.h
    ${LIBDIRQT}/MarcAPIInterface.h
    ${LIBDIRQT}/OrientationOptimizer.h
    ${LIBDIRQT}/OrientationOptimizerInterface.h
    ${LIBDIRQT}/slmcommons.h
    ${LIBDIRQT}/CustomVTKWidget.h
    ${LIBDIRQT}/toDllFromDll.h
)

include_directories(${CMAKE_CURRENT_BINARY_DIR})
include_directories(${LIBDIRQT})

qt_add_resources(MY_RESOURCES ${LIBDIRQT}/resources.qrc)

# =========================
# CREATE EXECUTABLE
# =========================
add_executable(MarcSLM
    ${SRC_FILES}
    ${HDR_FILES}
    ${UI_FILES}
    ${MY_RESOURCES}
)

if(BUILD_TESTING)
  add_executable(TransformMathTests tests/TransformMathTests.cpp)
  target_link_libraries(TransformMathTests PRIVATE MarcCore)
  set_target_properties(TransformMathTests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/tests"
    WIN32_EXECUTABLE FALSE
  )
  add_test(NAME TransformMathParity COMMAND TransformMathTests)

  add_executable(BuildConfigTests tests/BuildConfigTests.cpp)
  target_link_libraries(BuildConfigTests PRIVATE MarcCore)
  set_target_properties(BuildConfigTests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/tests"
    WIN32_EXECUTABLE FALSE
  )
  add_test(NAME BuildConfigSchemaAndJsonc COMMAND BuildConfigTests)

  add_executable(SvgLayerTests tests/SvgLayerTests.cpp)
  target_link_libraries(SvgLayerTests PRIVATE MarcCore)
  set_target_properties(SvgLayerTests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/tests"
    WIN32_EXECUTABLE FALSE
  )
  add_test(NAME SvgLayerAndWireframe COMMAND SvgLayerTests)

  add_executable(MeshIoContractTests tests/MeshIoContractTests.cpp)
  target_link_libraries(MeshIoContractTests PRIVATE MarcCore)
  set_target_properties(MeshIoContractTests PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/tests"
    WIN32_EXECUTABLE FALSE
  )
  add_test(NAME MeshIoContractAndV3Batch COMMAND MeshIoContractTests)
endif()

set(MAIN_APP_TARGET MarcSLM)  # Must be set AFTER add_executable

if(MARCSLM_BUILD_MACHINE AND TARGET MarcControl AND TARGET MarcSLM_Launcher)
    add_dependencies(MarcSLM MarcControl MarcSLM_Launcher)
endif()

set_target_properties(MarcSLM PROPERTIES WIN32_EXECUTABLE TRUE)
target_compile_definitions(MarcSLM PRIVATE QT_NO_TRANSLATION)

target_link_libraries(MarcSLM PRIVATE
    MarcCore
    MarcInfrastructure
    MarcPresentation

    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Svg
    Qt6::Xml
    Qt6::Concurrent
    Qt6::SvgWidgets

    ${VTK_LIBRARIES}

    ${CMAKE_CURRENT_SOURCE_DIR}/libmarcapi.dll.a
)

# Required for static VTK builds: registers OpenGL2, FreeType, UI, and
# InteractionStyle object-factory overrides so vtkRenderer::New(),
# vtkPolyDataMapper::New(), vtkTextActor::New(), etc. work without DLLs.
vtk_module_autoinit(
    TARGETS MarcSLM
    MODULES ${VTK_LIBRARIES}
)

# =========================
# MSVC SETTINGS
# =========================
if(MSVC)
    target_compile_options(MarcSLM PRIVATE 
        /std:c++17
        /wd4251
        /wd4275
        /permissive-
    )
    target_compile_definitions(MarcSLM PRIVATE
        _CRT_SECURE_NO_WARNINGS
        NOMINMAX
        WIN32_LEAN_AND_MEAN
    )
endif()

# =========================
# POST-BUILD: Deploy Qt Dependencies (Development Only)
# =========================
# Note: This is ONLY for running from the build directory during development.
# Production deployment uses the install rules below.

# Get Qt6 installation directory for windeployqt
get_target_property(Qt6Core_LOCATION Qt6::Core IMPORTED_LOCATION_RELEASE)
if(NOT Qt6Core_LOCATION)
    get_target_property(Qt6Core_LOCATION Qt6::Core IMPORTED_LOCATION_DEBUG)
endif()
if(NOT Qt6Core_LOCATION)
    get_target_property(Qt6Core_LOCATION Qt6::Core IMPORTED_LOCATION)
endif()

if(Qt6Core_LOCATION)
    get_filename_component(Qt6_BIN_DIR "${Qt6Core_LOCATION}" DIRECTORY)
    get_filename_component(Qt6_ROOT "${Qt6_BIN_DIR}" DIRECTORY)
else()
    # Fallback: Derive from Qt6_DIR
    # Qt6_DIR is usually .../lib/cmake/Qt6
    get_filename_component(Qt6_ROOT "${Qt6_DIR}/../../.." ABSOLUTE)
endif()

message(STATUS "Qt6 root directory: ${Qt6_ROOT}")

# Ensure vcpkg / CMake know which windeployqt to use
set(WINDEPLOYQT_EXECUTABLE "${Qt6_ROOT}/bin/windeployqt.exe" CACHE FILEPATH "Path to windeployqt.exe")

# ========================================
# MARC API & MINGW UCRT64 RUNTIME DISCOVERY
# ========================================
# libmarcapi.dll is built with MSYS2 MinGW-w64 UCRT64 and requires its matching
# libstdc++-6.dll, libgcc_s_seh-1.dll, and libwinpthread-1.dll alongside MarcSLM.exe.
set(MARCAPI_DLL "${CMAKE_CURRENT_SOURCE_DIR}/libmarcapi.dll")
set(MARCAPI_IMPORT_LIB "${CMAKE_CURRENT_SOURCE_DIR}/libmarcapi.dll.a")

set(MINGW_RUNTIME_DIR "C:/msys64/ucrt64/bin" CACHE PATH "Directory containing MinGW UCRT64 runtime DLLs required by libmarcapi.dll")
set(MINGW_RUNTIME_DLLS "")
foreach(_mingw_dll IN ITEMS libstdc++-6.dll libgcc_s_seh-1.dll libwinpthread-1.dll)
    if(EXISTS "${MINGW_RUNTIME_DIR}/${_mingw_dll}")
        list(APPEND MINGW_RUNTIME_DLLS "${MINGW_RUNTIME_DIR}/${_mingw_dll}")
    else()
        find_file(_found_${_mingw_dll} NAMES "${_mingw_dll}" PATHS ENV PATH NO_DEFAULT_PATH)
        if(_found_${_mingw_dll})
            list(APPEND MINGW_RUNTIME_DLLS "${_found_${_mingw_dll}}")
        else()
            message(WARNING "Required MinGW runtime DLL for libmarcapi.dll not found: ${_mingw_dll}")
        endif()
    endif()
endforeach()
message(STATUS "MinGW runtime DLLs for libmarcapi.dll: ${MINGW_RUNTIME_DLLS}")

# Post-build: Deploy Qt dependencies, libmarcapi.dll, and matching MinGW runtime DLLs
if(WIN32)
    set(_windeploy_targets "$<TARGET_FILE:${MAIN_APP_TARGET}>")
    if(MARCSLM_BUILD_MACHINE AND TARGET MarcControl AND TARGET MarcSLM_Launcher)
        list(APPEND _windeploy_targets
            "$<TARGET_FILE:MarcSLM_Launcher>"
            "$<TARGET_FILE:MarcControl>"
        )
    endif()

    add_custom_command(TARGET ${MAIN_APP_TARGET} POST_BUILD
        COMMAND "${Qt6_ROOT}/bin/windeployqt.exe"
            --dir "$<TARGET_FILE_DIR:${MAIN_APP_TARGET}>"
            --no-translations
            --no-system-d3d-compiler
            --no-opengl-sw
            "$<IF:$<CONFIG:Debug>,--debug,--release>"
            ${_windeploy_targets}
        COMMENT "Running windeployqt for development suite build ($<CONFIG>)"
    )

    if(EXISTS "${MARCAPI_DLL}")
        add_custom_command(TARGET ${MAIN_APP_TARGET} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${MARCAPI_DLL}"
                "$<TARGET_FILE_DIR:${MAIN_APP_TARGET}>"
            COMMENT "Copying libmarcapi.dll to $<TARGET_FILE_DIR:${MAIN_APP_TARGET}>"
        )
    else()
        message(WARNING "libmarcapi.dll not found at: ${MARCAPI_DLL}")
    endif()

    if(MINGW_RUNTIME_DLLS)
        add_custom_command(TARGET ${MAIN_APP_TARGET} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                ${MINGW_RUNTIME_DLLS}
                "$<TARGET_FILE_DIR:${MAIN_APP_TARGET}>"
            COMMENT "Copying matching MinGW UCRT64 runtime DLLs for libmarcapi.dll"
        )
    endif()
endif()

# ============================================================================
# PROFESSIONAL INSTALLATION CONFIGURATION
# ============================================================================
# Clean, self-contained Windows install tree:
#   - Executable + all load-time DLLs + Qt plugins together in bin/
#     (so Windows PE loader resolves all implicit imports immediately)
#   - Convenience MarcSLM.bat launcher & README.txt in install root
#   - Data files in data/ and shaders/
#
# Usage:
#   cmake --build build-msvc-release --config Release
#   cmake --install build-msvc-release --config Release
# ============================================================================

# Include the installer helper module
add_subdirectory(installer)

message(STATUS "========================================")
message(STATUS "Installation Configuration")
message(STATUS "========================================")
message(STATUS "Install prefix: ${CMAKE_INSTALL_PREFIX}")
message(STATUS "Target executable: bin/${MAIN_APP_TARGET}.exe")
message(STATUS "========================================")

# ---------------------------------------------------------------------------
# 1. Install the main executable to bin/ alongside its load-time DLLs
# ---------------------------------------------------------------------------
install(TARGETS ${MAIN_APP_TARGET}
    RUNTIME DESTINATION bin
    COMPONENT Application
)

# ---------------------------------------------------------------------------
# 2. Install libmarcapi.dll and its matching MinGW UCRT64 runtime DLLs to bin/
# ---------------------------------------------------------------------------
if(EXISTS "${MARCAPI_DLL}")
    install(FILES "${MARCAPI_DLL}"
        DESTINATION bin
        COMPONENT Runtime
    )
    message(STATUS "libmarcapi.dll will be installed to: bin/")
else()
    message(WARNING "libmarcapi.dll not found at: ${MARCAPI_DLL}")
endif()

if(MINGW_RUNTIME_DLLS)
    install(FILES ${MINGW_RUNTIME_DLLS}
        DESTINATION bin
        COMPONENT Runtime
    )
endif()

# ---------------------------------------------------------------------------
# 3. Deploy exact Qt6 DLLs, Qt plugins, qt.conf, and any shared target DLLs to bin/
# ---------------------------------------------------------------------------
set(_extra_suite_bins "")
if(MARCSLM_BUILD_MACHINE)
    list(APPEND _extra_suite_bins "MarcSLM_Launcher.exe" "MarcControl.dll")
endif()

install_runtime_dependencies(
    TARGET ${MAIN_APP_TARGET}
    DESTINATION bin
    QT_ROOT "${Qt6_ROOT}"
    EXTRA_BINARIES ${_extra_suite_bins}
)

# ---------------------------------------------------------------------------
# 4. Install additional data files (if they exist)
# ---------------------------------------------------------------------------
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/shaders")
    install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/shaders"
        DESTINATION .
        COMPONENT Data
        FILES_MATCHING
            PATTERN "*.vert"
            PATTERN "*.frag"
            PATTERN "*.glsl"
            PATTERN "*.hlsl"
    )
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/data")
    install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/data"
        DESTINATION .
        COMPONENT Data
    )
endif()

# ---------------------------------------------------------------------------
# 5. Create launcher batch files in install root for Slicer & Machine Control
# ---------------------------------------------------------------------------
set(LAUNCHER_SCRIPT_CONTENT "@echo off
REM ============================================================================
REM MarcSLM Slicer Suite Launcher
REM ============================================================================
setlocal
set \"APP_DIR=%~dp0\"
set \"BIN_DIR=%APP_DIR%bin\"
set \"PATH=%BIN_DIR%;%PATH%\"
\"%BIN_DIR%\\${MAIN_APP_TARGET}.exe\" %*
set EXIT_CODE=%ERRORLEVEL%
if %EXIT_CODE% NEQ 0 (
  echo.
  echo MarcSLM Slicer exited with error code: %EXIT_CODE%
  pause
)
endlocal
exit /b %EXIT_CODE%
")

file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/MarcSLM.bat" "${LAUNCHER_SCRIPT_CONTENT}")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/MarcSLM.bat"
    DESTINATION .
    COMPONENT Application
)

if(MARCSLM_BUILD_MACHINE)
    set(MACHINE_LAUNCHER_SCRIPT_CONTENT "@echo off
REM ============================================================================
REM MarcSLM Machine Control Standalone Launcher
REM ============================================================================
setlocal
set \"APP_DIR=%~dp0\"
set \"BIN_DIR=%APP_DIR%bin\"
set \"PATH=%BIN_DIR%;%PATH%\"
\"%BIN_DIR%\\MarcSLM_Launcher.exe\" %*
set EXIT_CODE=%ERRORLEVEL%
if %EXIT_CODE% NEQ 0 (
  echo.
  echo MarcSLM Machine Control exited with error code: %EXIT_CODE%
  pause
)
endlocal
exit /b %EXIT_CODE%
")
    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/MarcSLM_Machine.bat" "${MACHINE_LAUNCHER_SCRIPT_CONTENT}")
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/MarcSLM_Machine.bat"
        DESTINATION .
        COMPONENT MachineControl
    )
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Machine/LICENSE.txt")
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/Machine/LICENSE.txt"
        DESTINATION .
        COMPONENT Documentation
    )
endif()

# ---------------------------------------------------------------------------
# 6. Install comprehensive end-user help guide (README.txt & USER_GUIDE.md)
# ---------------------------------------------------------------------------
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/docs/USER_GUIDE.md"
    DESTINATION .
    RENAME "README.txt"
    COMPONENT Documentation
)
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/docs/USER_GUIDE.md"
    DESTINATION .
    COMPONENT Documentation
)

# ---------------------------------------------------------------------------
# 7. Installation summary & verification (runs at install time)
# ---------------------------------------------------------------------------
install(CODE "
    message(STATUS \"\")
    message(STATUS \"============================================================================\")
    message(STATUS \"MarcSLM Suite Installation Complete\")
    message(STATUS \"  Install location: \${CMAKE_INSTALL_PREFIX}\")
    message(STATUS \"  Slicer EXE:       \${CMAKE_INSTALL_PREFIX}/bin/${MAIN_APP_TARGET}.exe\")
    message(STATUS \"  Machine EXE:      \${CMAKE_INSTALL_PREFIX}/bin/MarcSLM_Launcher.exe\")
    message(STATUS \"  User Help Guide:  \${CMAKE_INSTALL_PREFIX}/README.txt\")
    message(STATUS \"============================================================================\")
    foreach(_req IN ITEMS
        \"bin/${MAIN_APP_TARGET}.exe\"
        \"bin/MarcSLM_Launcher.exe\"
        \"bin/MarcControl.dll\"
        \"bin/libmarcapi.dll\"
        \"bin/libstdc++-6.dll\"
        \"bin/RTC5DLLx64.dll\"
        \"bin/RTC5DLL.dll\"
        \"bin/RTC5Dat.dat\"
        \"bin/RTC5Out.out\"
        \"bin/RTC5RBF.rbf\"
        \"bin/qt.conf\"
        \"bin/platforms/qwindows.dll\"
        \"bin/iconengines/qsvgicon.dll\"
        \"README.txt\"
    )
        if(EXISTS \"\${CMAKE_INSTALL_PREFIX}/\${_req}\")
            message(STATUS \"  [OK] \${_req}\")
        else()
            message(WARNING \"  [MISSING] \${_req}\")
        endif()
    endforeach()
" COMPONENT Application)

# ---------------------------------------------------------------------------
# 9. Optional: Create convenient install targets
# ---------------------------------------------------------------------------

# Create custom targets for easy installation
add_custom_target(install_release
  COMMAND "${CMAKE_COMMAND}" --build "${CMAKE_BINARY_DIR}" --config Release --target ${MAIN_APP_TARGET}
  COMMAND "${CMAKE_COMMAND}" --install "${CMAKE_BINARY_DIR}" --config Release --prefix "${CMAKE_INSTALL_PREFIX}"
  WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
  COMMENT "Building and installing Release configuration to ${CMAKE_INSTALL_PREFIX}"
  VERBATIM
)

add_custom_target(install_debug
  COMMAND "${CMAKE_COMMAND}" --build "${CMAKE_BINARY_DIR}" --config Debug --target ${MAIN_APP_TARGET}
  COMMAND "${CMAKE_COMMAND}" --install "${CMAKE_BINARY_DIR}" --config Debug --prefix "${CMAKE_INSTALL_PREFIX}-debug"
  WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
  COMMENT "Building and installing Debug configuration to ${CMAKE_INSTALL_PREFIX}-debug"
  VERBATIM
)

message(STATUS "========================================")
message(STATUS "Custom targets available:")
message(STATUS "  install_release - Build and install Release")
message(STATUS "  install_debug   - Build and install Debug")
message(STATUS "========================================")

# ============================================================================
# END OF INSTALLATION CONFIGURATION
# ============================================================================
