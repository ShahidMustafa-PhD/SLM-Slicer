#ifndef MARCSLM_INFRASTRUCTURE_SCENE_SCENEPART_HPP
#define MARCSLM_INFRASTRUCTURE_SCENE_SCENEPART_HPP

#include "../../core/scene/PartTransform.hpp"
#include <QString>
#include <vtkPolyData.h>
#include <vtkSmartPointer.h>
#include <cstdint>

namespace MarcSLM {
namespace Scene {

/**
 * @brief Immutable geometry + mutable canonical spatial state for one loaded 3D part.
 *
 * Strict RAII: raw mesh is held by vtkSmartPointer<vtkPolyData>; ScenePart itself is
 * owned exclusively via std::unique_ptr<ScenePart> inside BuildPlateScene.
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
    Aabb3 worldBounds{};               // Exact rotated + translated mesh AABB
    bool visible = true;
    PartValidationFlags validation{};
};

/**
 * @brief Self-contained snapshot entry for thread-safe DLL slicing execution
 *        and Undo/Redo part restoration (Rule of Zero value type).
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

