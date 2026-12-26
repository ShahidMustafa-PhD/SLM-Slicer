#ifndef MARCSLM_CORE_CONFIG_BUILDCONFIG_HPP
#define MARCSLM_CORE_CONFIG_BUILDCONFIG_HPP

#include "BuildConfigSchema.hpp"
#include "BuildConfigSummary.hpp"

#include <array>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace MarcSLM {
namespace Config {

using BuildConfigOverrides = std::map<std::string, ParamValue>;

/**
 * @brief Complete resolved Unified DMLS Build & Laser Styles Configuration (Rule of Zero value type).
 *
 * Supports:
 * - Default initialization across all active schema keys, "machine_limits", and 22 "buildStyles"
 * - Merging `Defaults -> Global -> Per-Part Overrides` (both scalar keys & per-segment laser styles)
 *   while strictly locking `GlobalLocked` keys and syncing `layerThickness` across all 22 styles
 * - Cross-field domain & machine-limit validation + Volumetric Energy Density (VED) advisories
 * - Emitting clean, well-commented Unified JSONC matching the slicer DLL's self-contained schema
 */
class BuildConfig {
public:
    BuildConfig();

    void resetToDefaults();
    void resetGroupToDefaults(std::string_view tab, std::string_view group);

    // Scalar & composite ("buildStyles.<id>.<field>") accessors
    ParamValue value(std::string_view key) const;
    bool setValue(std::string_view key, const ParamValue& val);

    bool getBool(std::string_view key, bool fallback = false) const;
    int getInt(std::string_view key, int fallback = 0) const;
    double getDouble(std::string_view key, double fallback = 0.0) const;
    std::string getString(std::string_view key, std::string_view fallback = "") const;

    // Embedded 22 DMLS Thermal-Segment Laser & Galvo Scanner Styles
    const std::array<LaserBuildStyle, kCanonicalBuildStyleCount>& buildStyles() const noexcept {
        return m_buildStyles;
    }
    const LaserBuildStyle* findBuildStyle(int id) const noexcept;
    const LaserBuildStyle* findBuildStyleByName(std::string_view name) const noexcept;
    bool setBuildStyle(const LaserBuildStyle& style);
    bool setBuildStyleField(int id, std::string_view field, const ParamValue& val);
    void resetBuildStyleToDefault(int id);
    void resetAllBuildStylesToDefaults();

    // Preserves non-discarded future keys from newer DLL configs verbatim
    void setUnknownRawJsonLiteral(const std::string& key, const std::string& jsonLiteral);
    const std::map<std::string, std::string>& unknownRawJsonLiterals() const noexcept {
        return m_unknownRawLiterals;
    }
    void clearUnknownRawJsonLiterals() noexcept { m_unknownRawLiterals.clear(); }

    BuildConfigSummary toSummary() const;

    bool equals(const BuildConfig& other) const noexcept;

    /**
     * @brief Resolves a part's effective configuration:
     *        Starts from `globalConfig`, then applies `PerPartOverridable` scalar keys and
     *        `buildStyles.<id>.<field>` laser overrides while locking `GlobalLocked` keys
     *        and keeping all 22 `buildStyles[i].layerThickness` locked to global `layer_thickness`.
     */
    static BuildConfig resolveForPart(const BuildConfig& globalConfig,
                                      const BuildConfigOverrides& partOverrides);

    /**
     * @brief Removes any `GlobalLocked`, discarded, or invalid-typed keys from `overrides`.
     *        If `pruneMatchingGlobal` is provided, also removes keys matching global values.
     */
    static void sanitizeOverrides(BuildConfigOverrides& overrides,
                                  const BuildConfig* pruneMatchingGlobal = nullptr);

    /**
     * @brief Validates range constraints, support geometry invariants, and machine_limits ceilings.
     */
    std::vector<std::string> validate() const;

    /**
     * @brief Returns non-blocking engineering advisories for any scan segments exceeding max_ved_warn_j_mm3.
     */
    std::vector<std::string> vedWarnings() const;

    /**
     * @brief Formats the full unified configuration (including nested `machine_limits` and all 22
     *        `buildStyles`) as human-readable JSONC with `//` section banners and inline comments.
     */
    std::string toJsoncString(std::string_view headerComment = "",
                              const BuildConfigOverrides* partOverrides = nullptr) const;

private:
    void syncStylesLayerThickness() noexcept;

    std::map<std::string, ParamValue> m_values;
    std::array<LaserBuildStyle, kCanonicalBuildStyleCount> m_buildStyles{};
    std::map<std::string, std::string> m_unknownRawLiterals;
};

} // namespace Config
} // namespace MarcSLM

#endif // MARCSLM_CORE_CONFIG_BUILDCONFIG_HPP
