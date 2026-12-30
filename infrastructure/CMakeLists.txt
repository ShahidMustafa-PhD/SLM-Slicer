# Infrastructure library (VTK, DLL adapter)
# Depends on Qt6, VTK, and MarcCore
add_library(MarcInfrastructure STATIC
    VtkStlFileLoader.cpp
    VtkModelRenderer.cpp
    MarcDllAdapter.cpp
    MarcApiService.cpp
    MarcApiService.hpp
    io/PreviewProxyCache.cpp
    io/PreviewProxyCache.hpp
    paths/SuitePaths.cpp
    paths/SuitePaths.hpp
    machine/MachineControlBridge.cpp
    machine/MachineControlBridge.hpp
    config/JsoncConfigReader.cpp
    config/JsoncConfigReader.hpp
    scene/BuildPlateScene.cpp
    scene/SupportPreviewController.cpp
    vtk/TransformGizmoManager.cpp
    vtk/BuildPlateInteractorStyle.cpp
    vtk/BuildPlateViewport.cpp
    vtk/LayerWireframeViewport.cpp
    scene/BuildPlateScene.hpp
    scene/SupportPreviewController.hpp
    vtk/BuildPlateInteractorStyle.hpp
    vtk/BuildPlateViewport.hpp
    vtk/LayerWireframeViewport.hpp
)

target_link_libraries(MarcInfrastructure PUBLIC
    MarcCore
    Qt6::Core
    Qt6::Network
    Qt6::Widgets
    VTK::CommonCore
    VTK::CommonDataModel
    VTK::CommonTransforms
    VTK::FiltersCore
    VTK::FiltersGeneral
    VTK::FiltersSources
    VTK::IOGeometry
    VTK::RenderingAnnotation
    VTK::RenderingCore
    VTK::RenderingOpenGL2
    VTK::InteractionStyle
    VTK::InteractionWidgets
    VTK::GUISupportQt
)

# Initialize VTK object factories for static VTK linkage
vtk_module_autoinit(
    TARGETS MarcInfrastructure
    MODULES ${VTK_LIBRARIES}
)

# Link marcapi if available (MarcDllAdapter needs it)
# Check multiple possible locations for marcapi library
set(MARCAPI_FOUND FALSE)

# First check: project root directory (canonical location of libmarcapi.dll.a)
if(EXISTS "${CMAKE_SOURCE_DIR}/libmarcapi.dll.a")
    target_link_libraries(MarcInfrastructure PUBLIC "${CMAKE_SOURCE_DIR}/libmarcapi.dll.a")
    message(STATUS "MarcInfrastructure: Linked to libmarcapi.dll.a (project root)")
    set(MARCAPI_FOUND TRUE)
# Second check: MarcSLM directory (where runtime files are placed)
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../MarcSLM/libmarcapi.dll.a")
    target_link_libraries(MarcInfrastructure PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/../MarcSLM/libmarcapi.dll.a")
    message(STATUS "MarcInfrastructure: Linked to marcapi library (MarcSLM directory)")
    set(MARCAPI_FOUND TRUE)
# Third check: build-debug directory
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../build-debug/libmarcapi.dll.a")
    target_link_libraries(MarcInfrastructure PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/../build-debug/libmarcapi.dll.a")
    message(STATUS "MarcInfrastructure: Linked to marcapi library (build-debug directory)")
    set(MARCAPI_FOUND TRUE)
# Fourth check: build directory (fallback)
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../build/libmarcapi.dll.a")
    target_link_libraries(MarcInfrastructure PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/../build/libmarcapi.dll.a")
    message(STATUS "MarcInfrastructure: Linked to marcapi library (build directory)")
    set(MARCAPI_FOUND TRUE)
endif()

if(NOT MARCAPI_FOUND)
    message(WARNING "MarcInfrastructure: libmarcapi.dll.a not found in any expected location - MarcDllAdapter will rely on dynamic LoadLibrary")
endif()

target_include_directories(MarcInfrastructure PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/..
)

target_compile_features(MarcInfrastructure PUBLIC cxx_std_17)
set_target_properties(MarcInfrastructure PROPERTIES AUTOMOC ON)

# MSVC-specific settings
if(MSVC)
    target_compile_options(MarcInfrastructure PRIVATE 
        /wd4251  # Disable DLL interface warnings
        /wd4275  # Disable non-DLL interface base class warnings
    )
    set_source_files_properties(
        MarcApiService.cpp
        io/PreviewProxyCache.cpp
        paths/SuitePaths.cpp
        machine/MachineControlBridge.cpp
        config/JsoncConfigReader.cpp
        scene/BuildPlateScene.cpp
        scene/SupportPreviewController.cpp
        vtk/TransformGizmoManager.cpp
        vtk/BuildPlateInteractorStyle.cpp
        vtk/BuildPlateViewport.cpp
        vtk/LayerWireframeViewport.cpp
        PROPERTIES COMPILE_OPTIONS "/W4"
    )
endif()
