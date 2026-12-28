#ifndef MARCSLM_INFRASTRUCTURE_SCENE_SCENEPART_HPP
#define MARCSLM_INFRASTRUCTURE_SCENE_SCENEPART_HPP

#include "../../core/config/BuildConfig.hpp"
#include "../../core/scene/PartTransform.hpp"
#include "../../marc_qtsrc/MarcAPIInterface.h"

#include <QString>
#include <vtkPolyData.h>
#include <vtkSmartPointer.h>
#include <cstdint>

namespace MarcSLM {
namespace Scene {

enum class PartSupportState {
    None = 0,
    Generating,
    Fresh,
    Stale,
    Error
};

/**
 * @brief Per-part 3D support visualization mesh & diagnostic metadata (RAII-owned).
 */
struct PartSupportData {
    PartSupportState state = PartSupportState::None;
    MarcCoordinateFrame coordinateFrame = MARC_COORD_BUILD_PLATE_WORLD;
    vtkSmartPointer<vtkPolyData> mesh; // Support triangle mesh (world or part-local per coordinateFrame)
    Aabb3 bounds{};
    std::uint64_t triangleCount = 0;
    double overhangAreaMm2 = 0.0;
    double supportVolumeMm3 = 0.0;
    bool visible = true;
    QString sourceStlPath;
    QString lastError;
};

/**
 * @brief Immutable geometry + mutable canonical spatial & support state for one loaded 3D part.
 *
 * Strict RAII: raw mesh and optional support mesh are held by vtkSmartPointer<vtkPolyData>;
 * ScenePart itself is owned exclusively via std::unique_ptr<ScenePart> inside BuildPlateScene.
 */
struct ScenePart {
    PartId id = 0;
    QString name;
    QString sourceFilePath;            // Canonical original mesh file (.stl/.obj/.amf/.3mf/.pov/.inc)
    QString previewProxyStlPath;       // Optional session-temp binary STL proxy path (empty for native STL)

    MarcMeshFormat inputFormat = MARC_MESH_FORMAT_STL;
    MarcPovAxisMode povAxisMode = MARC_POV_AXIS_PRESERVE_XYZ;
    double unitScaleOverride = 0.0;    // <= 0.0 = auto/file unit; > 0.0 = custom unit-to-mm factor

    vtkSmartPointer<vtkPolyData> mesh; // Immutable raw mesh in DLL-matched mm coordinates
    Aabb3 rawBounds{};                 // Raw mesh AABB
    std::uint64_t triangleCount = 0;
    double volumeMm3 = 0.0;

    PartTransform transform{};
    std::uint64_t transformEpoch = 1;  // Monotonic counter incremented on every spatial/geometry change
    Aabb3 worldBounds{};               // Exact rotated + translated mesh AABB
    bool visible = true;
    PartValidationFlags validation{};

    PartSupportData support{};

    // Per-part DMLS experimental parameter overrides (excluding GlobalLocked keys)
    Config::BuildConfigOverrides configOverrides{};
    QString attachedConfigFilePath;

    bool hasCustomConfig() const noexcept { return !configOverrides.empty(); }
    int customOverrideCount() const noexcept { return static_cast<int>(configOverrides.size()); }
};

/**
 * @brief Self-contained snapshot entry for Undo/Redo part restoration (Rule of Zero value type).
 * Note: Duplicates clone `configOverrides` and format/axis/unit options into an independent part,
 * while starting with clean support state so misaligned supports are never copied.
 */
struct PartSnapshot {
    PartId id = 0;
    QString name;
    QString sourceFilePath;
    QString previewProxyStlPath;
    MarcMeshFormat inputFormat = MARC_MESH_FORMAT_STL;
    MarcPovAxisMode povAxisMode = MARC_POV_AXIS_PRESERVE_XYZ;
    double unitScaleOverride = 0.0;
    vtkSmartPointer<vtkPolyData> mesh;
    Aabb3 rawBounds{};
    std::uint64_t triangleCount = 0;
    double volumeMm3 = 0.0;
    PartTransform transform{};
    bool visible = true;
    Config::BuildConfigOverrides configOverrides{};
};

} // namespace Scene
} // namespace MarcSLM

#endif // MARCSLM_INFRASTRUCTURE_SCENE_SCENEPART_HPP
