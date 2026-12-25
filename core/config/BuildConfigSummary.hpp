#ifndef MARCSLM_CORE_CONFIG_BUILDCONFIGSUMMARY_HPP
#define MARCSLM_CORE_CONFIG_BUILDCONFIGSUMMARY_HPP

#include <string>

namespace MarcSLM {
namespace Config {

/**
 * @brief Pure C++17 summary of slicing & 3D support settings
 *        parsed from marc_build_config.json (JSONC).
 *
 * Kept strictly free of Qt and VTK dependencies so core logic can inspect it.
 * Note: Part Z elevation is owned exclusively by the GUI's per-part (X, Y, Z)
 * transform; legacy JSON "anchors" is not used.
 */
struct BuildConfigSummary {
    double layerThicknessMm = 0.05;          // "layer_thickness" (mm)
    double duplicateDistanceMm = 6.0;        // "duplicate_distance" (mm)

    bool supportMaterialEnabled = true;      // "support_material"
    bool support3dMeshEnabled = true;        // "support_3d_mesh_enabled"
    std::string supportType = "tree";        // "support_type": "pillar" | "tree" | "block" | "contour" | "gusset"

    bool supportExportMesh = true;           // "support_export_mesh"
    bool supportExportLowRes = true;         // "support_export_low_res"
    int supportExportCircleFacets = 6;       // "support_export_circle_facets"
    bool supportExportPartMesh = false;      // "support_export_part_mesh"
};

} // namespace Config
} // namespace MarcSLM

#endif // MARCSLM_CORE_CONFIG_BUILDCONFIGSUMMARY_HPP
