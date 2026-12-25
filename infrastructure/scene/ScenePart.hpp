#ifndef MARCSLM_INFRASTRUCTURE_SCENE_SCENEPART_HPP
#define MARCSLM_INFRASTRUCTURE_SCENE_SCENEPART_HPP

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
    bool fromV1Fallback = false;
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
    QString sourceFilePath;

    vtkSmartPointer<vtkPolyData> mesh; // Immutable raw mesh in file coordinates
    Aabb3 rawBounds{};                 // Raw mesh AABB
    std::uint64_t triangleCount = 0;
    double volumeMm3 = 0.0;

    PartTransform transform{};
    std::uint64_t transformEpoch = 1;  // Monotonic counter incremented on every spatial change
    Aabb3 worldBounds{};               // Exact rotated + translated mesh AABB
    bool visible = true;
    PartValidationFlags validation{};

    PartSupportData support{};
};

/**
 * @brief Self-contained snapshot entry for Undo/Redo part restoration (Rule of Zero value type).
 * Note: Duplicates start with clean support state so misaligned supports are never copied.
 */
struct PartSnapshot {
    PartId id = 0;
    QString name;
    QString sourceFilePath;
    vtkSmartPointer<vtkPolyData> mesh;
    Aabb3 rawBounds{};
    std::uint64_t triangleCount = 0;
    double volumeMm3 = 0.0;
    PartTransform transform{};
    bool visible = true;
};

} // namespace Scene
} // namespace MarcSLM

#endif // MARCSLM_INFRASTRUCTURE_SCENE_SCENEPART_HPP
