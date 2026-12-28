# Presentation library (ViewModels, UI widgets)
# Depends on Qt6, MarcCore, and MarcInfrastructure
add_library(MarcPresentation STATIC
    MainWindowViewModel.cpp
    ModelListWidget.cpp
    PropertiesPanel.cpp
    commands/SceneCommands.cpp
    theme/ThemeManager.cpp
    theme/ThemeManager.hpp
    widgets/IndustrialRibbonBar.cpp
    widgets/IndustrialRibbonBar.hpp
    resources/ribbon_icons.qrc
    widgets/ConfigParameterFormWidget.cpp
    widgets/ConfigParameterFormWidget.hpp
    widgets/GlobalSettingsDialog.cpp
    widgets/GlobalSettingsDialog.hpp
    widgets/PartConfigDialog.cpp
    widgets/PartConfigDialog.hpp
    widgets/LaserScanStylesWidget.cpp
    widgets/LaserScanStylesWidget.hpp
    widgets/SvgVectorCanvasWidget.cpp
    widgets/SvgVectorCanvasWidget.hpp
    widgets/LayerPreviewWindow.cpp
    widgets/LayerPreviewWindow.hpp
    widgets/MeshInterconversionDialog.cpp
    widgets/MeshInterconversionDialog.hpp
    widgets/SceneObjectListWidget.cpp
    widgets/TransformInspectorWidget.cpp
    widgets/SceneObjectListWidget.hpp
    widgets/TransformInspectorWidget.hpp
)

target_link_libraries(MarcPresentation PUBLIC
    MarcCore
    MarcInfrastructure
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Svg
)

target_include_directories(MarcPresentation PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/..
)

target_compile_features(MarcPresentation PUBLIC cxx_std_17)

# Enable Qt MOC and RCC for this library
set_target_properties(MarcPresentation PROPERTIES
    AUTOMOC ON
    AUTORCC ON
)

# MSVC-specific settings
if(MSVC)
    target_compile_options(MarcPresentation PRIVATE 
        /wd4251  # Disable DLL interface warnings
        /wd4275  # Disable non-DLL interface base class warnings
    )
    set_source_files_properties(
        commands/SceneCommands.cpp
        theme/ThemeManager.cpp
        widgets/IndustrialRibbonBar.cpp
        widgets/ConfigParameterFormWidget.cpp
        widgets/GlobalSettingsDialog.cpp
        widgets/PartConfigDialog.cpp
        widgets/LaserScanStylesWidget.cpp
        widgets/SvgVectorCanvasWidget.cpp
        widgets/LayerPreviewWindow.cpp
        widgets/MeshInterconversionDialog.cpp
        widgets/SceneObjectListWidget.cpp
        widgets/TransformInspectorWidget.cpp
        PROPERTIES COMPILE_OPTIONS "/W4"
    )
endif()
