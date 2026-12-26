#include "BuildConfigSchema.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <unordered_map>

namespace MarcSLM {
namespace Config {

namespace {

constexpr const char* kTabCore      = "Core & Machine";
constexpr const char* kTabScan      = "Scan Patterns";
constexpr const char* kTabFeatures  = "Features & Infill";
constexpr const char* kTabSupports  = "3D Supports";
constexpr const char* kTabExport2D  = "Export & Legacy 2D";

constexpr const char* kBannerHeader   = "MACHINE IDENTITY & SAFETY LIMITS";
constexpr const char* kBannerCore     = "CORE DMLS / SLM SLICING & LAYER CONFIGURATION";
constexpr const char* kBannerLegacy2D = "LEGACY 2D SUPPORT FALLBACK PARAMETERS (used only if support_3d_mesh_enabled = false)";
constexpr const char* kBannerToggles  = "SLICER FEATURE TOGGLES";
constexpr const char* kBannerSupport  = "3D MESH-BASED DMLS SUPPORT ARCHITECTURE & VISUALIZATION EXPORT";
constexpr const char* kBannerScan     = "DMLS SCAN-PATTERN ENGINE CONFIGURATION";

ParameterSpec makeDouble(const char* key, const char* label, const char* tab, const char* group,
                         const char* banner, const char* unit, double defVal,
                         double minV, double maxV, int dec, double step,
                         ParamScope scope, const char* comment) {
    ParameterSpec s;
    s.key = key; s.label = label; s.tab = tab; s.group = group;
    s.jsoncSectionBanner = banner; s.unit = unit; s.comment = comment;
    s.type = ParamValueType::Double; s.scope = scope; s.defaultValue = defVal;
    s.minVal = minV; s.maxVal = maxV; s.decimals = dec; s.step = step;
    return s;
}

ParameterSpec makeInt(const char* key, const char* label, const char* tab, const char* group,
                      const char* banner, const char* unit, int defVal,
                      int minV, int maxV, ParamScope scope, const char* comment) {
    ParameterSpec s;
    s.key = key; s.label = label; s.tab = tab; s.group = group;
    s.jsoncSectionBanner = banner; s.unit = unit; s.comment = comment;
    s.type = ParamValueType::Int; s.scope = scope; s.defaultValue = defVal;
    s.minVal = static_cast<double>(minV); s.maxVal = static_cast<double>(maxV);
    s.decimals = 0; s.step = 1.0;
    return s;
}

ParameterSpec makeBool(const char* key, const char* label, const char* tab, const char* group,
                       const char* banner, bool defVal, ParamScope scope, const char* comment) {
    ParameterSpec s;
    s.key = key; s.label = label; s.tab = tab; s.group = group;
    s.jsoncSectionBanner = banner; s.comment = comment;
    s.type = ParamValueType::Bool; s.scope = scope; s.defaultValue = defVal;
    return s;
}

ParameterSpec makeEnum(const char* key, const char* label, const char* tab, const char* group,
                       const char* banner, const char* defVal,
                       std::vector<std::string> options, ParamScope scope, const char* comment) {
    ParameterSpec s;
    s.key = key; s.label = label; s.tab = tab; s.group = group;
    s.jsoncSectionBanner = banner; s.comment = comment;
    s.type = ParamValueType::EnumString; s.scope = scope;
    s.defaultValue = std::string(defVal);
    s.enumOptions = std::move(options);
    return s;
}

ParameterSpec makeFreeString(const char* key, const char* label, const char* tab, const char* group,
                             const char* banner, const char* defVal,
                             ParamScope scope, const char* comment) {
    ParameterSpec s;
    s.key = key; s.label = label; s.tab = tab; s.group = group;
    s.jsoncSectionBanner = banner; s.comment = comment;
    s.type = ParamValueType::FreeString; s.scope = scope;
    s.defaultValue = std::string(defVal);
    return s;
}

LaserBuildStyle makeStyle(int id, const char* name, const char* desc, LaserStyleCategory cat,
                          int laserId, int laserMode, double power, double focus, double speed,
                          double hatch, double layerT, double ptDist, int ptDelay, int ptExp,
                          double jumpSpd, double jumpDly, double markDly, double polyDly) {
    LaserBuildStyle st;
    st.id = id;
    st.name = name;
    st.description = desc;
    st.category = cat;
    st.laserId = laserId;
    st.laserMode = laserMode;
    st.laserPower = power;
    st.laserFocus = focus;
    st.laserSpeed = speed;
    st.hatchSpacing = hatch;
    st.layerThickness = layerT;
    st.pointDistance = ptDist;
    st.pointDelay = ptDelay;
    st.pointExposureTime = ptExp;
    st.jumpSpeed = jumpSpd;
    st.jumpDelay = jumpDly;
    st.markDelay = markDly;
    st.polygonDelay = polyDly;
    return st;
}

bool equalsIgnoreCase(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

} // namespace

double LaserBuildStyle::computeVedJPerMm3(double effectiveLayerThicknessMm) const noexcept {
    const double t = (effectiveLayerThicknessMm > 0.0) ? effectiveLayerThicknessMm : layerThickness;
    if (laserPower <= 0.0 || laserSpeed <= 1e-6 || hatchSpacing <= 1e-6 || t <= 1e-6) {
        return 0.0;
    }
    return laserPower / (laserSpeed * hatchSpacing * t);
}

double LaserBuildStyle::computePointEnergyMj() const noexcept {
    if (laserPower <= 0.0 || pointExposureTime <= 0) {
        return 0.0;
    }
    return laserPower * (static_cast<double>(pointExposureTime) * 1e-3);
}

bool LaserBuildStyle::equalsTuning(const LaserBuildStyle& other, double eps) const noexcept {
    return laserId == other.laserId &&
           laserMode == other.laserMode &&
           pointDelay == other.pointDelay &&
           pointExposureTime == other.pointExposureTime &&
           std::abs(laserPower - other.laserPower) <= eps &&
           std::abs(laserFocus - other.laserFocus) <= eps &&
           std::abs(laserSpeed - other.laserSpeed) <= eps &&
           std::abs(hatchSpacing - other.hatchSpacing) <= eps &&
           std::abs(pointDistance - other.pointDistance) <= eps &&
           std::abs(jumpSpeed - other.jumpSpeed) <= eps &&
           std::abs(jumpDelay - other.jumpDelay) <= eps &&
           std::abs(markDelay - other.markDelay) <= eps &&
           std::abs(polygonDelay - other.polygonDelay) <= eps;
}

const std::vector<ParameterSpec>& BuildConfigSchema::allParameters() {
    static const std::vector<ParameterSpec> kSpecs = {
        // =====================================================================
        // SECTION 0: MACHINE IDENTITY & SAFETY LIMITS (8 keys — GlobalLocked)
        // =====================================================================
        makeFreeString("printer_id", "Printer / Machine ID", kTabCore, "Machine Identity & Safety Limits (Global)", kBannerHeader,
                       "MARC-DMLS-250", ParamScope::GlobalLocked,
                       "Target DMLS / LPBF machine identifier"),
        makeFreeString("material_id", "Powder Alloy / Material ID", kTabCore, "Machine Identity & Safety Limits (Global)", kBannerHeader,
                       "Ti6Al4V", ParamScope::GlobalLocked,
                       "Active metal powder alloy loaded in the build chamber (e.g. Ti6Al4V, IN718, 316L, AlSi10Mg)"),
        makeDouble("min_layer_time_sec", "Minimum Layer Time", kTabCore, "Machine Identity & Safety Limits (Global)", kBannerHeader,
                   "sec", 0.0, 0.0, 600.0, 1, 1.0, ParamScope::GlobalLocked,
                   "Minimum inter-layer thermal dwell time in seconds (0.0 = no extra pause)"),
        makeDouble("machine_limits.max_laser_power_w", "Max Laser Power Limit", kTabCore, "Machine Identity & Safety Limits (Global)", kBannerHeader,
                   "W", 1000.0, 50.0, 10000.0, 1, 25.0, ParamScope::GlobalLocked,
                   "Hardware maximum laser power ceiling in Watts"),
        makeDouble("machine_limits.max_scan_speed_mm_s", "Max Scan Speed Limit", kTabCore, "Machine Identity & Safety Limits (Global)", kBannerHeader,
                   "mm/s", 10000.0, 100.0, 50000.0, 1, 100.0, ParamScope::GlobalLocked,
                   "Galvo scanner maximum mark/exposure speed ceiling in mm/s"),
        makeDouble("machine_limits.max_jump_speed_mm_s", "Max Jump Speed Limit", kTabCore, "Machine Identity & Safety Limits (Global)", kBannerHeader,
                   "mm/s", 20000.0, 100.0, 100000.0, 1, 250.0, ParamScope::GlobalLocked,
                   "Galvo scanner maximum non-firing jump speed ceiling in mm/s"),
        makeDouble("machine_limits.min_hatch_spacing_mm", "Min Hatch Spacing Limit", kTabCore, "Machine Identity & Safety Limits (Global)", kBannerHeader,
                   "mm", 0.02, 0.005, 1.00, 3, 0.005, ParamScope::GlobalLocked,
                   "Minimum permitted continuous hatch spacing in mm"),
        makeDouble("machine_limits.max_ved_warn_j_mm3", "Max VED Warning Threshold", kTabCore, "Machine Identity & Safety Limits (Global)", kBannerHeader,
                   "J/mm^3", 350.0, 10.0, 5000.0, 1, 10.0, ParamScope::GlobalLocked,
                   "Volumetric Energy Density warning threshold in J/mm^3 (flags keyhole/overheating risk)"),

        // =====================================================================
        // SECTION 1: CORE DMLS / SLM SLICING & LAYER CONFIGURATION (15 keys)
        // =====================================================================
        makeDouble("beam_diameter", "Laser Beam Diameter", kTabCore, "Recoater & Optical Setup (Global)", kBannerCore,
                   "mm", 0.09, 0.01, 0.50, 3, 0.005, ParamScope::GlobalLocked,
                   "Laser spot diameter in mm (typical range: 0.05 - 0.15)"),
        makeDouble("layer_thickness", "Layer Thickness", kTabCore, "Recoater & Optical Setup (Global)", kBannerCore,
                   "mm", 0.2, 0.01, 0.50, 3, 0.01, ParamScope::GlobalLocked,
                   "Plate-wide locked recoater Z step in mm (typical DMLS: 0.02 - 0.20)"),
        makeDouble("first_layer_thickness", "First Layer Thickness", kTabCore, "Recoater & Optical Setup (Global)", kBannerCore,
                   "mm", 0.3, 0.01, 1.00, 3, 0.01, ParamScope::GlobalLocked,
                   "First build-plate layer thickness in mm (typical: 0.05 - 0.30)"),
        makeDouble("hatch_spacing", "Core Hatch Spacing", kTabCore, "Core Hatch & Islands", kBannerCore,
                   "mm", 0.1, 0.02, 1.00, 3, 0.01, ParamScope::PerPartOverridable,
                   "Part core hatch line spacing in mm (typical: 0.06 - 0.15)"),
        makeDouble("hatch_angle", "Base Hatch Angle", kTabCore, "Core Hatch & Islands", kBannerCore,
                   "deg", 45.0, 0.0, 360.0, 1, 1.0, ParamScope::PerPartOverridable,
                   "Part hatch angle in degrees (e.g. 0 = horizontal, 45, 67, 90 = vertical)"),
        makeDouble("island_width", "Checkerboard Island Width", kTabCore, "Core Hatch & Islands", kBannerCore,
                   "mm", 5.0, 0.5, 50.0, 2, 0.5, ParamScope::PerPartOverridable,
                   "Checkerboard island width in mm (typical: 3.0 - 10.0)"),
        makeDouble("island_height", "Checkerboard Island Height", kTabCore, "Core Hatch & Islands", kBannerCore,
                   "mm", 5.0, 0.5, 50.0, 2, 0.5, ParamScope::PerPartOverridable,
                   "Checkerboard island height in mm (typical: 3.0 - 10.0)"),
        makeInt("threads", "CPU Worker Threads", kTabCore, "Recoater & Optical Setup (Global)", kBannerCore,
                "threads", 12, 1, 128, ParamScope::GlobalLocked,
                "CPU worker threads (1 = deterministic single-thread, 4 - 16 = fast parallel)"),
        makeInt("z_steps_per_mm", "Z-Stage Resolution", kTabCore, "Recoater & Optical Setup (Global)", kBannerCore,
                "steps/mm", 1000, 1, 100000, ParamScope::GlobalLocked,
                "Z-stage resolution steps/mm"),
        makeInt("perimeters", "Contour Perimeters", kTabCore, "Contours & Compensation", kBannerCore,
                "loops", 4, 0, 20, ParamScope::PerPartOverridable,
                "Number of part contour loops (0 = no contours, 1 - 6 = contour count)"),
        makeDouble("anchors_layer_thickness", "Anchor Zone Layer Thickness", kTabCore, "Recoater & Optical Setup (Global)", kBannerCore,
                   "mm", 0.5, 0.01, 5.00, 3, 0.05, ParamScope::GlobalLocked,
                   "Legacy anchor zone layer thickness in mm"),
        makeDouble("xy_size_compensation", "XY Size Compensation", kTabCore, "Contours & Compensation", kBannerCore,
                   "mm", 0.1, -2.0, 2.0, 3, 0.01, ParamScope::PerPartOverridable,
                   "Part XY beam/shrinkage offset in mm (0.0 = exact CAD, >0 = grow, <0 = shrink)"),
        makeDouble("regions_overlap", "Multi-Region Overlap", kTabCore, "Contours & Compensation", kBannerCore,
                   "mm", 0.1, 0.0, 2.0, 3, 0.01, ParamScope::PerPartOverridable,
                   "Multi-region overlap in mm"),
        makeDouble("overhangs_angle", "Overhang Contour Angle", kTabCore, "Contours & Compensation", kBannerCore,
                   "deg", 45.0, 0.0, 85.0, 1, 1.0, ParamScope::PerPartOverridable,
                   "Part overhang contour threshold in degrees (0 - 80)"),
        makeBool("external_perimeters_first", "External Perimeters First", kTabCore, "Contours & Compensation", kBannerCore,
                 true, ParamScope::PerPartOverridable,
                 "Options: true (outer contour first) | false (inner contour first)"),

        // =====================================================================
        // SECTION 2: LEGACY 2D SUPPORT FALLBACK PARAMETERS (7 keys)
        // =====================================================================
        makeDouble("perimeter_hatch_spacing", "2D Perimeter Hatch Spacing", kTabExport2D, "Legacy 2D Support Fallback", kBannerLegacy2D,
                   "mm", 0.1, 0.02, 1.0, 3, 0.01, ParamScope::PerPartOverridable,
                   "Perimeter hatch spacing for legacy 2D support mode in mm"),
        makeDouble("support_material_spacing", "2D Support Line Spacing", kTabExport2D, "Legacy 2D Support Fallback", kBannerLegacy2D,
                   "mm", 2.0, 0.2, 20.0, 2, 0.1, ParamScope::PerPartOverridable,
                   "Legacy 2D support line spacing in mm"),
        makeDouble("support_material_angle", "2D Support Hatch Angle", kTabExport2D, "Legacy 2D Support Fallback", kBannerLegacy2D,
                   "deg", 45.0, 0.0, 360.0, 1, 1.0, ParamScope::PerPartOverridable,
                   "Legacy 2D support hatch angle in degrees"),
        makeDouble("support_material_model_clearance", "2D Support Model Clearance", kTabExport2D, "Legacy 2D Support Fallback", kBannerLegacy2D,
                   "mm", 2.3, 0.0, 10.0, 2, 0.1, ParamScope::PerPartOverridable,
                   "Legacy 2D horizontal clearance from model walls in mm"),
        makeDouble("support_material_pillar_size", "2D Support Pillar Size", kTabExport2D, "Legacy 2D Support Fallback", kBannerLegacy2D,
                   "mm", 2.0, 0.2, 10.0, 2, 0.1, ParamScope::PerPartOverridable,
                   "Legacy 2D support pillar width in mm"),
        makeDouble("support_material_pillar_spacing", "2D Support Pillar Spacing", kTabExport2D, "Legacy 2D Support Fallback", kBannerLegacy2D,
                   "mm", 6.0, 0.5, 25.0, 2, 0.5, ParamScope::PerPartOverridable,
                   "Legacy 2D support pillar center-to-center spacing in mm"),
        makeInt("support_material_max_layers", "2D Support Max Layers", kTabExport2D, "Legacy 2D Support Fallback", kBannerLegacy2D,
                "layers", 10, 0, 2000, ParamScope::PerPartOverridable,
                "Maximum layers for legacy 2D supports"),

        // =====================================================================
        // SECTION 3: SLICER FEATURE TOGGLES (14 keys)
        // =====================================================================
        makeBool("adaptive_slicing", "Adaptive Slicing", kTabFeatures, "Plate-Level Slicing (Global)", kBannerToggles,
                 false, ParamScope::GlobalLocked,
                 "Options: false (fixed layer_thickness) | true"),
        makeInt("fill_density", "Core Fill Density", kTabFeatures, "Infill & Shell Features", kBannerToggles,
                "%", 100, 0, 100, ParamScope::PerPartOverridable,
                "Core fill percentage (100 = solid metal part)"),
        makeBool("complete_objects", "Complete Objects Mode", kTabFeatures, "Plate-Level Slicing (Global)", kBannerToggles,
                 true, ParamScope::GlobalLocked,
                 "Options: true | false"),
        makeDouble("duplicate_distance", "Auto-Arrange Part Spacing", kTabFeatures, "Plate-Level Slicing (Global)", kBannerToggles,
                   "mm", 6.0, 0.0, 50.0, 2, 0.5, ParamScope::GlobalLocked,
                   "Minimum spacing between arranged parts in mm"),
        makeBool("fill_gaps", "Fill Thin-Wall Gaps", kTabFeatures, "Infill & Shell Features", kBannerToggles,
                 true, ParamScope::PerPartOverridable,
                 "Options: true (fill narrow thin-wall gaps) | false"),
        makeBool("extra_perimeters", "Extra Perimeters on Domes", kTabFeatures, "Infill & Shell Features", kBannerToggles,
                 true, ParamScope::PerPartOverridable,
                 "Options: true (add extra loops on shallow domes) | false"),
        makeBool("thin_walls", "Detect Thin Walls", kTabFeatures, "Infill & Shell Features", kBannerToggles,
                 true, ParamScope::PerPartOverridable,
                 "Options: true (detect & medial-axis thin walls) | false"),
        makeBool("infill_first", "Scan Infill Before Contours", kTabFeatures, "Infill & Shell Features", kBannerToggles,
                 true, ParamScope::PerPartOverridable,
                 "Options: true (scan hatches before contours) | false (contours first)"),
        makeBool("overhangs", "Detect Overhang Bridges", kTabFeatures, "Infill & Shell Features", kBannerToggles,
                 true, ParamScope::PerPartOverridable,
                 "Options: true (detect overhang perimeters/bridges) | false"),
        makeBool("support_material", "Enable Support Structures", kTabFeatures, "Support Master Controls", kBannerToggles,
                 true, ParamScope::PerPartOverridable,
                 "Master support switch -> Options: true (enable supports) | false (no supports)"),
        makeBool("match_horizontal_surfaces", "Match Horizontal Surfaces", kTabFeatures, "Infill & Shell Features", kBannerToggles,
                 true, ParamScope::PerPartOverridable,
                 "Options: true | false"),
        makeBool("interface_shells", "Enable Interface Shells", kTabFeatures, "Infill & Shell Features", kBannerToggles,
                 true, ParamScope::PerPartOverridable,
                 "Options: true | false"),
        makeInt("support_material_enforce_layers", "Support Enforced Bottom Layers", kTabFeatures, "Support Master Controls", kBannerToggles,
                "layers", 10, 0, 500, ParamScope::PerPartOverridable,
                "Enforced support layers from bottom"),
        makeDouble("support_material_threshold", "Support Threshold Angle", kTabFeatures, "Support Master Controls", kBannerToggles,
                   "deg", 45.0, 0.0, 89.0, 1, 1.0, ParamScope::PerPartOverridable,
                   "Support material threshold angle in degrees"),

        // =====================================================================
        // SECTION 4: 3D MESH-BASED DMLS SUPPORT ARCHITECTURE & EXPORT (30 keys)
        // (Support laser power/speed/style are configured in "buildStyles" #16, #17, #19)
        // =====================================================================
        makeBool("support_3d_mesh_enabled", "Use 3D Mesh Supports", kTabSupports, "3D Support Architecture", kBannerSupport,
                 true, ParamScope::PerPartOverridable,
                 "Options: true (3D mesh supports + STL export) | false (legacy 2D supports)"),
        makeEnum("support_type", "Support Structure Type", kTabSupports, "3D Support Architecture", kBannerSupport,
                 "pillar", {"pillar", "tree", "block", "contour", "gusset"}, ParamScope::PerPartOverridable,
                 "Options: \"pillar\" | \"tree\" | \"block\" | \"contour\" | \"gusset\""),
        makeEnum("support_pillar_shape", "Pillar Cross-Section Shape", kTabSupports, "3D Support Architecture", kBannerSupport,
                 "cylinder", {"cylinder", "square", "cross"}, ParamScope::PerPartOverridable,
                 "Options: \"cylinder\" | \"square\" | \"cross\" (applies to \"pillar\" shafts)"),
        makeDouble("support_overhang_angle", "Critical Overhang Angle", kTabSupports, "Overhang & Island Detection", kBannerSupport,
                   "deg", 45.0, 0.0, 80.0, 1, 1.0, ParamScope::PerPartOverridable,
                   "Critical angle from horizontal XY in deg (range: 0 - 80; typical: 40 - 45)"),
        makeBool("support_buildplate_only", "Build-Plate Supports Only", kTabSupports, "Overhang & Island Detection", kBannerSupport,
                 false, ParamScope::PerPartOverridable,
                 "Options: false (allow part-to-part + build-plate) | true (build-plate Z=0 only)"),
        makeBool("support_detect_sharp_edges", "Pin Downward Sharp Edges", kTabSupports, "Overhang & Island Detection", kBannerSupport,
                 true, ParamScope::PerPartOverridable,
                 "Options: true (support downward knife/crease edges) | false"),
        makeBool("support_detect_local_minima", "Pin Local Minima Tips", kTabSupports, "Overhang & Island Detection", kBannerSupport,
                 true, ParamScope::PerPartOverridable,
                 "Options: true (always pin isolated floating island tips) | false"),
        makeDouble("support_min_island_area", "Minimum Downskin Island Area", kTabSupports, "Overhang & Island Detection", kBannerSupport,
                   "mm^2", 0.15, 0.01, 20.0, 2, 0.05, ParamScope::PerPartOverridable,
                   "Minimum downskin patch area in mm^2 for multi-support grid"),

        makeDouble("support_pillar_diameter", "Pillar / Branch Diameter", kTabSupports, "Columns, Clearance & Resolution", kBannerSupport,
                   "mm", 1.2, 0.30, 8.00, 2, 0.1, ParamScope::PerPartOverridable,
                   "Main support column/branch diameter in mm (range: 0.4 - 5.0)"),
        makeDouble("support_min_pillar_diameter", "Min Wall-Slimmed Diameter", kTabSupports, "Columns, Clearance & Resolution", kBannerSupport,
                   "mm", 0.6, 0.20, 5.00, 2, 0.05, ParamScope::PerPartOverridable,
                   "Slimmed shaft diameter near vertical walls in mm (range: 0.3 - 2.0)"),
        makeDouble("support_pillar_spacing", "Support Grid Spacing", kTabSupports, "Columns, Clearance & Resolution", kBannerSupport,
                   "mm", 2.5, 0.50, 15.0, 2, 0.25, ParamScope::PerPartOverridable,
                   "Center-to-center support spacing / grid pitch in mm (range: 1.0 - 8.0)"),
        makeDouble("support_edge_offset", "Overhang Edge Inset", kTabSupports, "Columns, Clearance & Resolution", kBannerSupport,
                   "mm", 0.35, 0.00, 5.00, 2, 0.05, ParamScope::PerPartOverridable,
                   "Inward inset from overhang outer edge in mm (range: 0.0 - 2.0)"),
        makeDouble("support_xy_clearance", "Vertical Wall XY Clearance", kTabSupports, "Columns, Clearance & Resolution", kBannerSupport,
                   "mm", 0.6, 0.00, 5.00, 2, 0.05, ParamScope::PerPartOverridable,
                   "Minimum lateral clearance from adjacent vertical part walls in mm"),
        makeInt("support_circle_facets", "Slicing Mesh Facets per Ring", kTabSupports, "Columns, Clearance & Resolution", kBannerSupport,
                "facets", 16, 4, 64, ParamScope::PerPartOverridable,
                "Slicing mesh ring resolution (range: 6 - 32; 16 = smooth slicing)"),

        makeDouble("support_tip_diameter", "Breakaway Tip Diameter", kTabSupports, "Breakaway Teeth & Base Foot", kBannerSupport,
                   "mm", 0.45, 0.15, 3.00, 2, 0.05, ParamScope::PerPartOverridable,
                   "Breakaway tooth/tip contact diameter in mm (smaller = easier removal: 0.30 - 0.80)"),
        makeDouble("support_tip_height", "Breakaway Tip Taper Height", kTabSupports, "Breakaway Teeth & Base Foot", kBannerSupport,
                   "mm", 1.2, 0.10, 10.0, 2, 0.1, ParamScope::PerPartOverridable,
                   "Conical breakaway tooth taper height in mm (range: 0.4 - 4.0)"),
        makeDouble("support_tooth_penetration", "Skin Z-Penetration", kTabSupports, "Breakaway Teeth & Base Foot", kBannerSupport,
                   "mm", 0.10, 0.00, 1.00, 3, 0.01, ParamScope::PerPartOverridable,
                   "3D Z-penetration into part skin in mm for reliable fusion (0.05 - 0.25)"),
        makeBool("support_bottom_teeth_enabled", "Enable Lower Upskin Teeth", kTabSupports, "Breakaway Teeth & Base Foot", kBannerSupport,
                 true, ParamScope::PerPartOverridable,
                 "Options: true (tapered breakaway tips on lower part upskins) | false"),
        makeDouble("support_base_diameter", "Build-Plate Base Diameter", kTabSupports, "Breakaway Teeth & Base Foot", kBannerSupport,
                   "mm", 2.2, 0.40, 10.0, 2, 0.1, ParamScope::PerPartOverridable,
                   "Flared anchor foot diameter on build plate Z=0 in mm"),
        makeDouble("support_base_height", "Build-Plate Base Height", kTabSupports, "Breakaway Teeth & Base Foot", kBannerSupport,
                   "mm", 1.0, 0.00, 5.00, 2, 0.1, ParamScope::PerPartOverridable,
                   "Flared anchor foot height on build plate Z=0 in mm (0.0 = no flare)"),

        makeDouble("support_xy_overlap", "2D Melt-Pool XY Overlap", kTabSupports, "Support Hatching & Scan Order", kBannerSupport,
                   "mm", 0.05, 0.00, 1.00, 3, 0.01, ParamScope::PerPartOverridable,
                   "Controlled 2D melt-pool overlap into part slice in mm (0.0 = flush trim)"),
        makeBool("support_contour_enabled", "Emit Support Border Contour", kTabSupports, "Support Hatching & Scan Order", kBannerSupport,
                 true, ParamScope::PerPartOverridable,
                 "Options: true (emit single SupportContourVolume border) | false (hatches only)"),
        makeDouble("support_hatch_spacing", "Support Hatch Spacing", kTabSupports, "Support Hatching & Scan Order", kBannerSupport,
                   "mm", 0.18, 0.04, 1.00, 3, 0.01, ParamScope::PerPartOverridable,
                   "Support internal hatch spacing in mm (coarser than part for easy breakaway)"),
        makeDouble("support_hatch_angle", "Support Initial Hatch Angle", kTabSupports, "Support Hatching & Scan Order", kBannerSupport,
                   "deg", 45.0, 0.0, 360.0, 1, 1.0, ParamScope::PerPartOverridable,
                   "Initial support hatch angle on layer 0 in degrees"),
        makeDouble("support_hatch_rotation", "Support Layer Hatch Rotation", kTabSupports, "Support Hatching & Scan Order", kBannerSupport,
                   "deg", 67.0, 0.0, 180.0, 1, 1.0, ParamScope::PerPartOverridable,
                   "Per-layer hatch rotation increment in degrees (67 deg homogenizes stress)"),
        makeBool("support_scan_first", "Scan Supports Before Part", kTabSupports, "Support Hatching & Scan Order", kBannerSupport,
                 true, ParamScope::PerPartOverridable,
                 "Options: true (scan supports before part on each layer) | false (part first)"),

        makeBool("support_export_mesh", "Export 3D Support STL", kTabExport2D, "3D Visualization Export (Global)", kBannerSupport,
                 true, ParamScope::GlobalLocked,
                 "Options: true (save OutPut/[model]_Supports_[type].stl) | false"),
        makeBool("support_export_low_res", "Low-Res Support Preview STL", kTabExport2D, "3D Visualization Export (Global)", kBannerSupport,
                 true, ParamScope::GlobalLocked,
                 "Options: true (lightweight low-poly STL for fast 3D viewing) | false (full slicing res)"),
        makeInt("support_export_circle_facets", "Preview STL Facets per Ring", kTabExport2D, "3D Visualization Export (Global)", kBannerSupport,
                "facets", 6, 4, 32, ParamScope::GlobalLocked,
                "Low-res STL facets per ring when support_export_low_res=true (range: 4 - 16; 6 = hex)"),
        makeBool("support_export_part_mesh", "Export Elevated Part STL", kTabExport2D, "3D Visualization Export (Global)", kBannerSupport,
                 true, ParamScope::GlobalLocked,
                 "Options: true (also save OutPut/[model]_Part_Elevated.stl for 3D overlay) | false"),

        // =====================================================================
        // SECTION 5: DMLS SCAN-PATTERN ENGINE CONFIGURATION (15 keys)
        // =====================================================================
        makeEnum("scan_strategy", "Primary Core Scan Strategy", kTabScan, "Strategy & Layer Rotation", kBannerScan,
                 "checkerboard", {"checkerboard", "stripes", "meander", "unidirectional", "concentric"},
                 ParamScope::PerPartOverridable,
                 "Options: \"checkerboard\" (default) | \"stripes\" | \"meander\" | \"unidirectional\" | \"concentric\""),
        makeEnum("scan_upskin_strategy", "Upskin Surface Strategy", kTabScan, "Strategy & Layer Rotation", kBannerScan,
                 "", {"", "checkerboard", "stripes", "meander", "unidirectional", "concentric"},
                 ParamScope::PerPartOverridable,
                 "Optional override for Top/Upskin surfaces (\"\" = use scan_strategy)"),
        makeEnum("scan_downskin_strategy", "Downskin Overhang Strategy", kTabScan, "Strategy & Layer Rotation", kBannerScan,
                 "", {"", "checkerboard", "stripes", "meander", "unidirectional", "concentric"},
                 ParamScope::PerPartOverridable,
                 "Optional override for Overhang/Downskin surfaces (\"\" = use scan_strategy)"),
        makeDouble("scan_layer_rotation", "Per-Layer Hatch Rotation", kTabScan, "Strategy & Layer Rotation", kBannerScan,
                   "deg", 67.0, 0.0, 180.0, 1, 1.0, ParamScope::PerPartOverridable,
                   "Per-layer hatch rotation increment in deg (67.0 = quasi-isotropic DMLS default)"),
        makeDouble("scan_stripe_width", "Stripe Band Width", kTabScan, "Stripes & Checkerboard Islands", kBannerScan,
                   "mm", 5.0, 0.5, 50.0, 2, 0.5, ParamScope::PerPartOverridable,
                   "Stripe band width in mm when scan_strategy = \"stripes\""),
        makeDouble("scan_stripe_overlap", "Adjacent Stripe Overlap", kTabScan, "Stripes & Checkerboard Islands", kBannerScan,
                   "mm", 0.10, 0.00, 1.00, 3, 0.01, ParamScope::PerPartOverridable,
                   "Positive overlap between adjacent stripes in mm"),
        makeDouble("scan_island_overlap", "Adjacent Island Overlap", kTabScan, "Stripes & Checkerboard Islands", kBannerScan,
                   "mm", 0.10, 0.00, 1.00, 3, 0.01, ParamScope::PerPartOverridable,
                   "Positive overlap between adjacent islands in mm"),
        makeDouble("scan_island_shift_x", "Per-Layer Island X Shift", kTabScan, "Stripes & Checkerboard Islands", kBannerScan,
                   "mm", 1.0, 0.00, 50.0, 2, 0.25, ParamScope::PerPartOverridable,
                   "Per-layer island grid X shift in mm to stagger vertical seams"),
        makeDouble("scan_island_shift_y", "Per-Layer Island Y Shift", kTabScan, "Stripes & Checkerboard Islands", kBannerScan,
                   "mm", 1.0, 0.00, 50.0, 2, 0.25, ParamScope::PerPartOverridable,
                   "Per-layer island grid Y shift in mm to stagger vertical seams"),
        makeBool("scan_island_alternate_90", "Alternate Island Hatches 90 deg", kTabScan, "Stripes & Checkerboard Islands", kBannerScan,
                 true, ParamScope::PerPartOverridable,
                 "Options: true (rotate adjacent checkerboard cells by 90 deg) | false"),
        makeEnum("scan_island_order", "Island Scan Ordering", kTabScan, "Gas Flow & Vector Filtering", kBannerScan,
                 "gas_flow", {"gas_flow", "checkerboard_2pass", "randomized", "raster"},
                 ParamScope::PerPartOverridable,
                 "Options: \"gas_flow\" | \"checkerboard_2pass\" | \"randomized\" | \"raster\""),
        makeDouble("scan_gas_flow_angle", "Chamber Gas Flow Angle", kTabScan, "Gas Flow & Vector Filtering", kBannerScan,
                   "deg", 90.0, 0.0, 360.0, 1, 5.0, ParamScope::GlobalLocked,
                   "Chamber shielding gas flow direction in deg (90 = -Y->+Y)"),
        makeBool("scan_bidirectional", "Bidirectional Meander Hatches", kTabScan, "Gas Flow & Vector Filtering", kBannerScan,
                 true, ParamScope::PerPartOverridable,
                 "Options: true (alternating meander vectors) | false (unidirectional)"),
        makeDouble("scan_min_vector_length", "Min Laser Vector Length", kTabScan, "Gas Flow & Vector Filtering", kBannerScan,
                   "mm", 0.10, 0.00, 2.00, 3, 0.01, ParamScope::PerPartOverridable,
                   "Minimum laser scan vector length in mm"),
        makeDouble("scan_contour_hatch_overlap", "Contour-to-Hatch Overlap", kTabScan, "Gas Flow & Vector Filtering", kBannerScan,
                   "mm", 0.04, 0.00, 0.50, 3, 0.01, ParamScope::PerPartOverridable,
                   "Radial overlap of core hatches into innermost contour loop in mm")
    };
    return kSpecs;
}

const ParameterSpec* BuildConfigSchema::findParameter(std::string_view key) {
    static const auto kIndex = []() {
        std::unordered_map<std::string_view, const ParameterSpec*> map;
        for (const auto& s : allParameters()) {
            map.emplace(s.key, &s);
        }
        return map;
    }();
    const auto it = kIndex.find(key);
    return (it != kIndex.end()) ? it->second : nullptr;
}

std::vector<std::string> BuildConfigSchema::tabNames() {
    return {kTabCore, kTabScan, kTabFeatures, kTabSupports, kTabExport2D};
}

bool BuildConfigSchema::isDiscardedLegacyKey(std::string_view key) noexcept {
    // Superseded top-level keys (anchors removed; support laser parameters now live in buildStyles #16/#17/#19)
    return key == "anchors" ||
           key == "support_build_style_id" ||
           key == "support_laser_power" ||
           key == "support_laser_speed";
}

bool BuildConfigSchema::valuesEqual(const ParamValue& a, const ParamValue& b, double eps) noexcept {
    if (a.index() != b.index()) {
        return false;
    }
    if (const auto* ba = std::get_if<bool>(&a)) {
        return *ba == std::get<bool>(b);
    }
    if (const auto* ia = std::get_if<int>(&a)) {
        return *ia == std::get<int>(b);
    }
    if (const auto* da = std::get_if<double>(&a)) {
        return std::abs(*da - std::get<double>(b)) <= eps;
    }
    if (const auto* sa = std::get_if<std::string>(&a)) {
        return *sa == std::get<std::string>(b);
    }
    return true;
}

const std::array<LaserBuildStyle, kCanonicalBuildStyleCount>& BuildConfigSchema::defaultBuildStyles() {
    static const std::array<LaserBuildStyle, kCanonicalBuildStyleCount> kStyles = {{
        makeStyle(1,  "CoreContour_Volume",               "core contour on volume",          LaserStyleCategory::CorePart,          1, 0, 180.0, 0.10,  600.0, 0.090, 0.2, 0.050, 2, 100, 1000.0, 250.0, 100.0, 50.0),
        makeStyle(2,  "CoreContour_Overhang",             "core contour on powder",          LaserStyleCategory::CorePart,          1, 0, 160.0, 0.12,  500.0, 0.085, 0.2, 0.040, 2, 110, 1000.0, 250.0, 100.0, 50.0),
        makeStyle(3,  "HollowShell1Contour_Volume",       "shell1 contour on volume",        LaserStyleCategory::HollowShell1,      1, 0, 170.0, 0.10,  650.0, 0.080, 0.2, 0.050, 2,  90, 1000.0, 250.0, 100.0, 50.0),
        makeStyle(4,  "HollowShell1Contour_Overhang",     "shell1 contour on powder",        LaserStyleCategory::HollowShell1,      1, 0, 160.0, 0.12,  550.0, 0.080, 0.2, 0.045, 2,  95, 1000.0, 250.0, 100.0, 50.0),
        makeStyle(5,  "HollowShell2Contour_Volume",       "shell2 contour on volume",        LaserStyleCategory::HollowShell2,      1, 0, 165.0, 0.11,  620.0, 0.080, 0.2, 0.045, 2, 100, 1000.0, 250.0, 100.0, 50.0),
        makeStyle(6,  "HollowShell2Contour_Overhang",     "shell2 contour on powder",        LaserStyleCategory::HollowShell2,      1, 0, 155.0, 0.12,  500.0, 0.075, 0.2, 0.040, 2, 105, 1000.0, 250.0, 100.0, 50.0),
        makeStyle(7,  "CoreOverhangHatch",                "core hatch on powder",            LaserStyleCategory::CorePart,          1, 0, 190.0, 0.12,  900.0, 0.100, 0.2, 0.060, 1,  85, 1000.0, 250.0, 100.0, 50.0),
        makeStyle(8,  "CoreNormalHatch",                  "core hatch on volume",            LaserStyleCategory::CorePart,          1, 0, 200.0, 0.15, 1000.0, 0.100, 0.2, 0.070, 1,  80, 1000.0, 250.0, 100.0, 50.0),
        makeStyle(9,  "CoreContourHatch",                 "core contour hatch",              LaserStyleCategory::CorePart,          1, 0, 195.0, 0.10,  950.0, 0.100, 0.2, 0.060, 1,  90, 1000.0, 250.0, 100.0, 50.0),
        makeStyle(10, "HollowShell1OverhangHatch",        "shell1 hatch on powder",          LaserStyleCategory::HollowShell1,      1, 0, 175.0, 0.13,  800.0, 0.090, 0.2, 0.060, 1,  85, 1000.0, 250.0, 100.0, 50.0),
        makeStyle(11, "HollowShell1NormalHatch",          "shell1 hatch on volume",          LaserStyleCategory::HollowShell1,      1, 0, 180.0, 0.13,  850.0, 0.090, 0.2, 0.060, 1,  80, 1000.0, 250.0, 100.0, 50.0),
        makeStyle(12, "HollowShell1ContourHatch",         "shell1 contour hatch",            LaserStyleCategory::HollowShell1,      1, 0, 170.0, 0.11,  750.0, 0.085, 0.2, 0.055, 1,  85, 1000.0, 250.0, 100.0, 50.0),
        makeStyle(13, "HollowShell2OverhangHatch",        "shell2 hatch on powder",          LaserStyleCategory::HollowShell2,      1, 0, 165.0, 0.13,  780.0, 0.085, 0.2, 0.055, 1,  80, 1000.0, 250.0, 100.0, 50.0),
        makeStyle(14, "HollowShell2NormalHatch",          "shell2 hatch on volume",          LaserStyleCategory::HollowShell2,      1, 0, 170.0, 0.13,  800.0, 0.085, 0.2, 0.055, 1,  80, 1000.0, 250.0, 100.0, 50.0),
        makeStyle(15, "HollowShell2ContourHatch",         "shell2 contour hatch",            LaserStyleCategory::HollowShell2,      1, 0, 160.0, 0.11,  700.0, 0.080, 0.2, 0.050, 1,  85, 1000.0, 250.0, 100.0, 50.0),
        makeStyle(16, "SupportContourVolume",             "support contour",                 LaserStyleCategory::SupportsAndPoints, 1, 1, 140.0, 0.20,  600.0, 0.180, 0.2, 0.070, 1,  60, 1000.0, 250.0, 100.0, 50.0),
        makeStyle(17, "SupportHatch",                     "support hatch",                   LaserStyleCategory::SupportsAndPoints, 1, 1, 130.0, 0.20,  800.0, 0.180, 0.2, 0.070, 1,  60, 1000.0, 250.0, 100.0, 50.0),
        makeStyle(18, "PointSequence",                    "point sequence",                  LaserStyleCategory::SupportsAndPoints, 1, 2,  80.0, 0.15,    0.0, 0.000, 0.2, 0.100, 5, 150, 1000.0, 250.0, 100.0, 50.0),
        makeStyle(19, "ExternalSupports",                 "external supports",               LaserStyleCategory::SupportsAndPoints, 1, 1, 125.0, 0.20,  700.0, 0.180, 0.2, 0.060, 1,  70, 1000.0, 250.0, 100.0, 50.0),
        makeStyle(20, "CoreContourHatchOverhang",         "core contour hatch - overhang",   LaserStyleCategory::CorePart,          1, 0, 185.0, 0.12,  900.0, 0.090, 0.2, 0.060, 1,  95, 1000.0, 250.0, 100.0, 50.0),
        makeStyle(21, "HollowShell1ContourHatchOverhang", "shell1 contour hatch - overhang", LaserStyleCategory::HollowShell1,      1, 0, 170.0, 0.12,  850.0, 0.085, 0.2, 0.055, 1,  90, 1000.0, 250.0, 100.0, 50.0),
        makeStyle(22, "HollowShell2ContourHatchOverhang", "shell2 contour hatch - overhang", LaserStyleCategory::HollowShell2,      1, 0, 165.0, 0.12,  820.0, 0.085, 0.2, 0.055, 1,  90, 1000.0, 250.0, 100.0, 50.0)
    }};
    return kStyles;
}

const LaserBuildStyle* BuildConfigSchema::findDefaultBuildStyle(int id) noexcept {
    if (id < 1 || id > static_cast<int>(kCanonicalBuildStyleCount)) {
        return nullptr;
    }
    return &defaultBuildStyles()[static_cast<std::size_t>(id - 1)];
}

const LaserBuildStyle* BuildConfigSchema::findDefaultBuildStyleByName(std::string_view name) noexcept {
    for (const auto& st : defaultBuildStyles()) {
        if (equalsIgnoreCase(st.name, name)) {
            return &st;
        }
    }
    return nullptr;
}

const char* BuildConfigSchema::styleCategoryDisplayName(LaserStyleCategory cat) noexcept {
    switch (cat) {
        case LaserStyleCategory::CorePart:          return "Core Part";
        case LaserStyleCategory::HollowShell1:      return "Hollow Shell 1";
        case LaserStyleCategory::HollowShell2:      return "Hollow Shell 2";
        case LaserStyleCategory::SupportsAndPoints: return "Supports & Points";
    }
    return "Core Part";
}

const std::vector<std::string>& BuildConfigSchema::editableStyleFieldNames() {
    static const std::vector<std::string> kFields = {
        "laserId",
        "laserMode",
        "laserPower",
        "laserFocus",
        "laserSpeed",
        "hatchSpacing",
        "pointDistance",
        "pointDelay",
        "pointExposureTime",
        "jumpSpeed",
        "jumpDelay",
        "markDelay",
        "polygonDelay"
    };
    return kFields;
}

std::string BuildConfigSchema::makeStyleOverrideKey(int styleId, std::string_view field) {
    return "buildStyles." + std::to_string(styleId) + "." + std::string(field);
}

bool BuildConfigSchema::parseStyleOverrideKey(std::string_view key, int& outStyleId, std::string& outField) {
    constexpr std::string_view kPrefix = "buildStyles.";
    if (key.size() <= kPrefix.size() || key.substr(0, kPrefix.size()) != kPrefix) {
        return false;
    }
    const std::string_view rest = key.substr(kPrefix.size());
    const std::size_t dotPos = rest.find('.');
    if (dotPos == std::string_view::npos || dotPos == 0 || dotPos + 1 >= rest.size()) {
        return false;
    }

    int parsedId = 0;
    for (std::size_t i = 0; i < dotPos; ++i) {
        const char ch = rest[i];
        if (ch < '0' || ch > '9') return false;
        parsedId = parsedId * 10 + (ch - '0');
    }
    if (parsedId < 1 || parsedId > static_cast<int>(kCanonicalBuildStyleCount)) {
        return false;
    }

    const std::string fieldStr(rest.substr(dotPos + 1));
    const auto& validFields = editableStyleFieldNames();
    if (std::find(validFields.begin(), validFields.end(), fieldStr) == validFields.end()) {
        return false;
    }

    outStyleId = parsedId;
    outField = fieldStr;
    return true;
}

bool BuildConfigSchema::readStyleField(const LaserBuildStyle& style,
                                       std::string_view field,
                                       ParamValue& outVal) noexcept {
    if (field == "laserId")           { outVal = style.laserId; return true; }
    if (field == "laserMode")         { outVal = style.laserMode; return true; }
    if (field == "laserPower")        { outVal = style.laserPower; return true; }
    if (field == "laserFocus")        { outVal = style.laserFocus; return true; }
    if (field == "laserSpeed")        { outVal = style.laserSpeed; return true; }
    if (field == "hatchSpacing")      { outVal = style.hatchSpacing; return true; }
    if (field == "pointDistance")     { outVal = style.pointDistance; return true; }
    if (field == "pointDelay")        { outVal = style.pointDelay; return true; }
    if (field == "pointExposureTime") { outVal = style.pointExposureTime; return true; }
    if (field == "jumpSpeed")         { outVal = style.jumpSpeed; return true; }
    if (field == "jumpDelay")         { outVal = style.jumpDelay; return true; }
    if (field == "markDelay")         { outVal = style.markDelay; return true; }
    if (field == "polygonDelay")      { outVal = style.polygonDelay; return true; }
    return false;
}

bool BuildConfigSchema::writeStyleField(LaserBuildStyle& style,
                                        std::string_view field,
                                        const ParamValue& val) noexcept {
    auto asInt = [&](int minV, int maxV, int& target) -> bool {
        if (const auto* iv = std::get_if<int>(&val)) {
            target = std::clamp(*iv, minV, maxV);
            return true;
        }
        if (const auto* dv = std::get_if<double>(&val)) {
            target = std::clamp(static_cast<int>(std::llround(*dv)), minV, maxV);
            return true;
        }
        return false;
    };

    auto asDouble = [&](double minV, double maxV, double& target) -> bool {
        if (const auto* dv = std::get_if<double>(&val)) {
            target = std::clamp(*dv, minV, maxV);
            return true;
        }
        if (const auto* iv = std::get_if<int>(&val)) {
            target = std::clamp(static_cast<double>(*iv), minV, maxV);
            return true;
        }
        return false;
    };

    if (field == "laserId")           return asInt(1, 16, style.laserId);
    if (field == "laserMode")         return asInt(0, 2, style.laserMode);
    if (field == "laserPower")        return asDouble(0.0, 10000.0, style.laserPower);
    if (field == "laserFocus")        return asDouble(-20.0, 20.0, style.laserFocus);
    if (field == "laserSpeed")        return asDouble(0.0, 50000.0, style.laserSpeed);
    if (field == "hatchSpacing")      return asDouble(0.0, 10.0, style.hatchSpacing);
    if (field == "pointDistance")     return asDouble(0.0, 10.0, style.pointDistance);
    if (field == "pointDelay")        return asInt(0, 1000000, style.pointDelay);
    if (field == "pointExposureTime") return asInt(0, 1000000, style.pointExposureTime);
    if (field == "jumpSpeed")         return asDouble(1.0, 100000.0, style.jumpSpeed);
    if (field == "jumpDelay")         return asDouble(0.0, 1000000.0, style.jumpDelay);
    if (field == "markDelay")         return asDouble(0.0, 1000000.0, style.markDelay);
    if (field == "polygonDelay")      return asDouble(0.0, 1000000.0, style.polygonDelay);
    return false;
}

std::string BuildConfigSchema::formatOverrideDisplayLabel(std::string_view key) {
    if (const ParameterSpec* spec = findParameter(key)) {
        return spec->label;
    }
    int styleId = 0;
    std::string field;
    if (parseStyleOverrideKey(key, styleId, field)) {
        const LaserBuildStyle* st = findDefaultBuildStyle(styleId);
        const std::string segName = st ? st->name : ("Style#" + std::to_string(styleId));
        return segName + "." + field;
    }
    return std::string(key);
}

} // namespace Config
} // namespace MarcSLM
