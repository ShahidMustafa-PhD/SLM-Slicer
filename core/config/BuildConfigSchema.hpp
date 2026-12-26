#ifndef MARCSLM_CORE_CONFIG_BUILDCONFIGSCHEMA_HPP
#define MARCSLM_CORE_CONFIG_BUILDCONFIGSCHEMA_HPP

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace MarcSLM {
namespace Config {

enum class ParamValueType {
    Bool = 0,
    Int,
    Double,
    EnumString,
    FreeString
};

enum class ParamScope {
    GlobalLocked = 0,      // Shared across the entire build plate (machine identity, limits, layer_thickness)
    PerPartOverridable     // Customizable per part for DMLS process, support, & laser scan experimentation
};

using ParamValue = std::variant<bool, int, double, std::string>;

struct ParameterSpec {
    std::string key;
    std::string label;
    std::string tab;
    std::string group;
    std::string jsoncSectionBanner;
    std::string unit;
    std::string comment;
    ParamValueType type = ParamValueType::Double;
    ParamScope scope = ParamScope::PerPartOverridable;
    ParamValue defaultValue;
    double minVal = 0.0;
    double maxVal = 0.0;
    int decimals = 2;
    double step = 0.1;
    std::vector<std::string> enumOptions;
};

enum class LaserStyleCategory {
    CorePart = 0,      // IDs: 1, 2, 7, 8, 9, 20
    HollowShell1,      // IDs: 3, 4, 10, 11, 12, 21
    HollowShell2,      // IDs: 5, 6, 13, 14, 15, 22
    SupportsAndPoints  // IDs: 16, 17, 18, 19
};

constexpr std::size_t kCanonicalBuildStyleCount = 22;

/**
 * @brief One thermal-segment laser & galvo scanner exposure style in "buildStyles" (.marc v2).
 *
 * Delay units are microseconds (us). SCANLAB RTC [10 us] ticks = us / 10.
 */
struct LaserBuildStyle {
    int id = 1;
    std::string name;
    std::string description;
    LaserStyleCategory category = LaserStyleCategory::CorePart;

    int laserId = 1;
    int laserMode = 0;           // 0 = CW Core, 1 = Modulated Support, 2 = Pulsed Point
    double laserPower = 200.0;   // W
    double laserFocus = 0.10;    // mm
    double laserSpeed = 1000.0;  // mm/s (0.0 for PointSequence)
    double hatchSpacing = 0.100; // mm   (0.0 for PointSequence)
    double layerThickness = 0.2; // mm   (plate-locked to global layer_thickness)
    double pointDistance = 0.050;// mm
    int pointDelay = 1;          // us
    int pointExposureTime = 80;  // us
    double jumpSpeed = 1000.0;   // mm/s
    double jumpDelay = 250.0;    // us
    double markDelay = 100.0;    // us
    double polygonDelay = 50.0;  // us

    /**
     * @brief Volumetric Energy Density VED = P / (v * h * t) in J/mm^3
     *        (returns 0.0 for pulsed point styles where speed or hatchSpacing is 0).
     */
    double computeVedJPerMm3(double effectiveLayerThicknessMm) const noexcept;

    /**
     * @brief Single-point pulse energy E = P * (pointExposureTime_us * 1e-6) * 1e3 in mJ.
     */
    double computePointEnergyMj() const noexcept;

    /**
     * @brief Compares all per-segment editable laser & galvo tuning parameters
     *        (ignoring plate-wide synced layerThickness).
     */
    bool equalsTuning(const LaserBuildStyle& other, double eps = 1e-6) const noexcept;
};

/**
 * @brief Single Source of Truth for the Unified Master DMLS Build & Laser Styles JSONC schema.
 *
 * Pure C++17 (zero Qt or VTK dependencies). Covers:
 *  - Machine identity ("printer_id", "material_id", "min_layer_time_sec") & nested "machine_limits"
 *  - All active DMLS slicing, feature, 3D support, legacy 2D support, and scan-pattern parameters
 *  - All 22 embedded thermal-segment laser & galvo scanner styles ("buildStyles")
 *  - Composite override key encoding ("buildStyles.<id>.<field>") for seamless per-part overrides
 */
class BuildConfigSchema {
public:
    static const std::vector<ParameterSpec>& allParameters();
    static const ParameterSpec* findParameter(std::string_view key);
    static std::vector<std::string> tabNames();
    static bool isDiscardedLegacyKey(std::string_view key) noexcept;
    static bool valuesEqual(const ParamValue& a, const ParamValue& b, double eps = 1e-7) noexcept;

    // 22 Canonical DMLS Thermal-Segment Laser & Scanner Styles
    static const std::array<LaserBuildStyle, kCanonicalBuildStyleCount>& defaultBuildStyles();
    static const LaserBuildStyle* findDefaultBuildStyle(int id) noexcept;
    static const LaserBuildStyle* findDefaultBuildStyleByName(std::string_view name) noexcept;
    static const char* styleCategoryDisplayName(LaserStyleCategory cat) noexcept;

    // Composite override keys ("buildStyles.<id>.<field>") used in BuildConfigOverrides
    static const std::vector<std::string>& editableStyleFieldNames();
    static std::string makeStyleOverrideKey(int styleId, std::string_view field);
    static bool parseStyleOverrideKey(std::string_view key, int& outStyleId, std::string& outField);
    static bool readStyleField(const LaserBuildStyle& style, std::string_view field, ParamValue& outVal) noexcept;
    static bool writeStyleField(LaserBuildStyle& style, std::string_view field, const ParamValue& val) noexcept;
    static std::string formatOverrideDisplayLabel(std::string_view key);
};

} // namespace Config
} // namespace MarcSLM

#endif // MARCSLM_CORE_CONFIG_BUILDCONFIGSCHEMA_HPP
