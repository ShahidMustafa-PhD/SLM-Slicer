# Core library (domain + application layers)
# Pure C++17, no Qt or VTK dependencies
add_library(MarcCore STATIC
    # Domain layer
    domain/Model.cpp
    domain/BuildPlate.cpp
    scene/TransformMath.cpp
    config/JsoncStripper.cpp
    config/BuildConfigSchema.cpp
    config/BuildConfig.cpp
    io/MarcMeshIoContract.cpp
    svg/SvgLayerParser.cpp
    svg/OuterPerimeterExtractor.cpp
    
    # Application layer
    application/usecases/AddModelUseCase.cpp
)

target_include_directories(MarcCore PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/..
)

target_compile_features(MarcCore PUBLIC cxx_std_17)

# Keep the new transform-math and JSONC implementation warning-clean under MSVC.
if(MSVC)
    set_source_files_properties(
        scene/TransformMath.cpp
        config/JsoncStripper.cpp
        config/BuildConfigSchema.cpp
        config/BuildConfig.cpp
        io/MarcMeshIoContract.cpp
        svg/SvgLayerParser.cpp
        svg/OuterPerimeterExtractor.cpp
        PROPERTIES COMPILE_OPTIONS "/W4"
    )
endif()

# No external dependencies for core library
# This ensures domain logic remains framework-agnostic
