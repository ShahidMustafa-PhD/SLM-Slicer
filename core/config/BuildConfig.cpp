#include "BuildConfig.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <set>
#include <sstream>

namespace MarcSLM {
namespace Config {

namespace {

std::string escapeJsonString(std::string_view s) {
    std::string out;
    out.reserve(s.size() + 2);
    out.push_back('"');
    for (char c : s) {
        switch (c) {
        case '"':  out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:   out.push_back(c); break;
        }
    }
    out.push_back('"');
    return out;
}

std::string formatDoubleCompact(double val, int maxDecimals) {
    char buf[64];
    const int dec = std::clamp(maxDecimals, 1, 6);
    std::snprintf(buf, sizeof(buf), "%.*f", dec, val);
    std::string s(buf);
    while (s.size() > 2 && s.back() == '0' && s[s.size() - 2] != '.') {
        s.pop_back();
    }
    if (s == "-0.0") {
        s = "0.0";
    }
    return s;
}

std::string formatDoubleFixed(double val, int decimals) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.*f", std::clamp(decimals, 1, 6), val);
    std::string s(buf);
    if (s.size() >= 2 && s[0] == '-' && std::abs(val) < 1e-12) {
        s.erase(0, 1);
    }
    return s;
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

bool isTopHeaderOrMachineLimitKey(std::string_view key) noexcept {
    return key == "printer_id" ||
           key == "material_id" ||
           key == "min_layer_time_sec" ||
           key.substr(0, 15) == "machine_limits.";
}

ParamValue coerceValueToSpec(const ParameterSpec& spec, const ParamValue& raw, bool* okOut = nullptr) {
    bool ok = true;
    ParamValue out = spec.defaultValue;

    switch (spec.type) {
    case ParamValueType::Bool:
        if (const auto* b = std::get_if<bool>(&raw)) {
            out = *b;
        } else if (const auto* iv = std::get_if<int>(&raw)) {
            out = (*iv != 0);
        } else {
            ok = false;
        }
        break;
    case ParamValueType::Int:
        if (const auto* iv = std::get_if<int>(&raw)) {
            out = std::clamp(*iv, static_cast<int>(spec.minVal), static_cast<int>(spec.maxVal));
        } else if (const auto* dv = std::get_if<double>(&raw)) {
            out = std::clamp(static_cast<int>(std::llround(*dv)),
                             static_cast<int>(spec.minVal),
                             static_cast<int>(spec.maxVal));
        } else {
            ok = false;
        }
        break;
    case ParamValueType::Double:
        if (const auto* dv = std::get_if<double>(&raw)) {
            out = std::clamp(*dv, spec.minVal, spec.maxVal);
        } else if (const auto* iv = std::get_if<int>(&raw)) {
            out = std::clamp(static_cast<double>(*iv), spec.minVal, spec.maxVal);
        } else {
            ok = false;
        }
        break;
    case ParamValueType::EnumString:
        if (const auto* sv = std::get_if<std::string>(&raw)) {
            const auto it = std::find(spec.enumOptions.begin(), spec.enumOptions.end(), *sv);
            if (it != spec.enumOptions.end()) {
                out = *sv;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
        break;
    case ParamValueType::FreeString:
        if (const auto* sv = std::get_if<std::string>(&raw)) {
            out = *sv;
        } else {
            ok = false;
        }
        break;
    }

    if (okOut) {
        *okOut = ok;
    }
    return out;
}

} // namespace

BuildConfig::BuildConfig() {
    resetToDefaults();
}

void BuildConfig::resetToDefaults() {
    m_values.clear();
    for (const auto& spec : BuildConfigSchema::allParameters()) {
        m_values[spec.key] = spec.defaultValue;
    }
    resetAllBuildStylesToDefaults();
}

void BuildConfig::resetGroupToDefaults(std::string_view tab, std::string_view group) {
    for (const auto& spec : BuildConfigSchema::allParameters()) {
        if ((tab.empty() || spec.tab == tab) && (group.empty() || spec.group == group)) {
            m_values[spec.key] = spec.defaultValue;
        }
    }
    syncStylesLayerThickness();
}

void BuildConfig::syncStylesLayerThickness() noexcept {
    const double lt = getDouble("layer_thickness", 0.2);
    for (auto& st : m_buildStyles) {
        st.layerThickness = lt;
    }
}

ParamValue BuildConfig::value(std::string_view key) const {
    int styleId = 0;
    std::string styleField;
    if (BuildConfigSchema::parseStyleOverrideKey(key, styleId, styleField)) {
        if (const LaserBuildStyle* st = findBuildStyle(styleId)) {
            ParamValue out;
            if (BuildConfigSchema::readStyleField(*st, styleField, out)) {
                return out;
            }
        }
    }

    const auto it = m_values.find(std::string(key));
    if (it != m_values.end()) {
        return it->second;
    }
    if (const auto* spec = BuildConfigSchema::findParameter(key)) {
        return spec->defaultValue;
    }
    return false;
}

bool BuildConfig::setValue(std::string_view key, const ParamValue& val) {
    if (BuildConfigSchema::isDiscardedLegacyKey(key)) {
        return false;
    }

    int styleId = 0;
    std::string styleField;
    if (BuildConfigSchema::parseStyleOverrideKey(key, styleId, styleField)) {
        return setBuildStyleField(styleId, styleField, val);
    }

    const ParameterSpec* spec = BuildConfigSchema::findParameter(key);
    if (!spec) {
        return false;
    }
    bool ok = false;
    ParamValue coerced = coerceValueToSpec(*spec, val, &ok);
    if (!ok) {
        return false;
    }
    m_values[spec->key] = std::move(coerced);
    if (spec->key == "layer_thickness") {
        syncStylesLayerThickness();
    }
    return true;
}

bool BuildConfig::getBool(std::string_view key, bool fallback) const {
    const ParamValue v = value(key);
    if (const auto* b = std::get_if<bool>(&v)) return *b;
    return fallback;
}

int BuildConfig::getInt(std::string_view key, int fallback) const {
    const ParamValue v = value(key);
    if (const auto* i = std::get_if<int>(&v)) return *i;
    if (const auto* d = std::get_if<double>(&v)) return static_cast<int>(std::llround(*d));
    return fallback;
}

double BuildConfig::getDouble(std::string_view key, double fallback) const {
    const ParamValue v = value(key);
    if (const auto* d = std::get_if<double>(&v)) return *d;
    if (const auto* i = std::get_if<int>(&v)) return static_cast<double>(*i);
    return fallback;
}

std::string BuildConfig::getString(std::string_view key, std::string_view fallback) const {
    const ParamValue v = value(key);
    if (const auto* s = std::get_if<std::string>(&v)) return *s;
    return std::string(fallback);
}

const LaserBuildStyle* BuildConfig::findBuildStyle(int id) const noexcept {
    if (id < 1 || id > static_cast<int>(kCanonicalBuildStyleCount)) {
        return nullptr;
    }
    return &m_buildStyles[static_cast<std::size_t>(id - 1)];
}

const LaserBuildStyle* BuildConfig::findBuildStyleByName(std::string_view name) const noexcept {
    for (const auto& st : m_buildStyles) {
        if (equalsIgnoreCase(st.name, name)) {
            return &st;
        }
    }
    return nullptr;
}

bool BuildConfig::setBuildStyle(const LaserBuildStyle& style) {
    if (style.id < 1 || style.id > static_cast<int>(kCanonicalBuildStyleCount)) {
        return false;
    }
    const auto idx = static_cast<std::size_t>(style.id - 1);
    const LaserBuildStyle& canonical = BuildConfigSchema::defaultBuildStyles()[idx];
    LaserBuildStyle updated = style;
    updated.id = canonical.id;
    updated.name = canonical.name;
    updated.category = canonical.category;
    if (updated.description.empty()) {
        updated.description = canonical.description;
    }
    updated.layerThickness = getDouble("layer_thickness", 0.2);
    m_buildStyles[idx] = std::move(updated);
    return true;
}

bool BuildConfig::setBuildStyleField(int id, std::string_view field, const ParamValue& val) {
    if (id < 1 || id > static_cast<int>(kCanonicalBuildStyleCount)) {
        return false;
    }
    LaserBuildStyle& target = m_buildStyles[static_cast<std::size_t>(id - 1)];
    if (!BuildConfigSchema::writeStyleField(target, field, val)) {
        return false;
    }
    target.layerThickness = getDouble("layer_thickness", 0.2);
    return true;
}

void BuildConfig::resetBuildStyleToDefault(int id) {
    if (id < 1 || id > static_cast<int>(kCanonicalBuildStyleCount)) {
        return;
    }
    const auto idx = static_cast<std::size_t>(id - 1);
    m_buildStyles[idx] = BuildConfigSchema::defaultBuildStyles()[idx];
    m_buildStyles[idx].layerThickness = getDouble("layer_thickness", 0.2);
}

void BuildConfig::resetAllBuildStylesToDefaults() {
    m_buildStyles = BuildConfigSchema::defaultBuildStyles();
    syncStylesLayerThickness();
}

void BuildConfig::setUnknownRawJsonLiteral(const std::string& key, const std::string& jsonLiteral) {
    if (key == "machine_limits" || key == "buildStyles") {
        return;
    }
    if (BuildConfigSchema::isDiscardedLegacyKey(key) || BuildConfigSchema::findParameter(key) != nullptr) {
        return;
    }
    m_unknownRawLiterals[key] = jsonLiteral;
}

BuildConfigSummary BuildConfig::toSummary() const {
    BuildConfigSummary s;
    s.layerThicknessMm = getDouble("layer_thickness", 0.2);
    s.duplicateDistanceMm = getDouble("duplicate_distance", 6.0);
    s.supportMaterialEnabled = getBool("support_material", true);
    s.support3dMeshEnabled = getBool("support_3d_mesh_enabled", true);
    s.supportType = getString("support_type", "pillar");
    s.supportExportMesh = getBool("support_export_mesh", true);
    s.supportExportLowRes = getBool("support_export_low_res", true);
    s.supportExportCircleFacets = getInt("support_export_circle_facets", 6);
    s.supportExportPartMesh = getBool("support_export_part_mesh", true);
    return s;
}

bool BuildConfig::equals(const BuildConfig& other) const noexcept {
    if (m_unknownRawLiterals != other.m_unknownRawLiterals) {
        return false;
    }
    for (const auto& spec : BuildConfigSchema::allParameters()) {
        if (!BuildConfigSchema::valuesEqual(value(spec.key), other.value(spec.key))) {
            return false;
        }
    }
    for (std::size_t i = 0; i < kCanonicalBuildStyleCount; ++i) {
        if (!m_buildStyles[i].equalsTuning(other.m_buildStyles[i])) {
            return false;
        }
    }
    return true;
}

BuildConfig BuildConfig::resolveForPart(const BuildConfig& globalConfig,
                                        const BuildConfigOverrides& partOverrides) {
    BuildConfig effective = globalConfig;
    for (const auto& kv : partOverrides) {
        int styleId = 0;
        std::string styleField;
        if (BuildConfigSchema::parseStyleOverrideKey(kv.first, styleId, styleField)) {
            effective.setBuildStyleField(styleId, styleField, kv.second);
            continue;
        }

        const ParameterSpec* spec = BuildConfigSchema::findParameter(kv.first);
        if (!spec || spec->scope != ParamScope::PerPartOverridable) {
            // Strictly enforce GlobalLocked keys (layer_thickness, machine_limits, gas flow, etc.)
            continue;
        }
        effective.setValue(spec->key, kv.second);
    }
    effective.syncStylesLayerThickness();
    return effective;
}

void BuildConfig::sanitizeOverrides(BuildConfigOverrides& overrides,
                                    const BuildConfig* pruneMatchingGlobal) {
    for (auto it = overrides.begin(); it != overrides.end(); ) {
        int styleId = 0;
        std::string styleField;
        if (BuildConfigSchema::parseStyleOverrideKey(it->first, styleId, styleField)) {
            LaserBuildStyle probe = *BuildConfigSchema::findDefaultBuildStyle(styleId);
            if (!BuildConfigSchema::writeStyleField(probe, styleField, it->second)) {
                it = overrides.erase(it);
                continue;
            }
            ParamValue coerced;
            BuildConfigSchema::readStyleField(probe, styleField, coerced);
            if (pruneMatchingGlobal &&
                BuildConfigSchema::valuesEqual(coerced, pruneMatchingGlobal->value(it->first))) {
                it = overrides.erase(it);
                continue;
            }
            it->second = std::move(coerced);
            ++it;
            continue;
        }

        const ParameterSpec* spec = BuildConfigSchema::findParameter(it->first);
        if (!spec || spec->scope != ParamScope::PerPartOverridable) {
            it = overrides.erase(it);
            continue;
        }
        bool ok = false;
        ParamValue coerced = coerceValueToSpec(*spec, it->second, &ok);
        if (!ok) {
            it = overrides.erase(it);
            continue;
        }
        if (pruneMatchingGlobal &&
            BuildConfigSchema::valuesEqual(coerced, pruneMatchingGlobal->value(spec->key))) {
            it = overrides.erase(it);
            continue;
        }
        it->second = std::move(coerced);
        ++it;
    }
}

std::vector<std::string> BuildConfig::validate() const {
    std::vector<std::string> errors;

    const double pillarDia = getDouble("support_pillar_diameter", 1.2);
    const double minPillarDia = getDouble("support_min_pillar_diameter", 0.6);
    const double tipDia = getDouble("support_tip_diameter", 0.45);
    const double baseDia = getDouble("support_base_diameter", 2.2);

    if (minPillarDia > pillarDia + 1e-6) {
        errors.emplace_back("support_min_pillar_diameter cannot exceed support_pillar_diameter.");
    }
    if (tipDia > pillarDia + 1e-6) {
        errors.emplace_back("support_tip_diameter cannot exceed support_pillar_diameter.");
    }
    if (baseDia + 1e-6 < minPillarDia) {
        errors.emplace_back("support_base_diameter must be >= support_min_pillar_diameter.");
    }

    const double islandW = getDouble("island_width", 5.0);
    const double islandH = getDouble("island_height", 5.0);
    const double shiftX = getDouble("scan_island_shift_x", 1.0);
    const double shiftY = getDouble("scan_island_shift_y", 1.0);

    if (shiftX > islandW + 1e-6) {
        errors.emplace_back("scan_island_shift_x cannot exceed island_width.");
    }
    if (shiftY > islandH + 1e-6) {
        errors.emplace_back("scan_island_shift_y cannot exceed island_height.");
    }

    const double lt = getDouble("layer_thickness", 0.2);
    if (lt <= 0.0) {
        errors.emplace_back("layer_thickness must be > 0 mm.");
    }

    // Validate all 22 laser scan styles against machine_limits
    const double maxPowerW = getDouble("machine_limits.max_laser_power_w", 1000.0);
    const double maxScanSpd = getDouble("machine_limits.max_scan_speed_mm_s", 10000.0);
    const double maxJumpSpd = getDouble("machine_limits.max_jump_speed_mm_s", 20000.0);
    const double minHatchMm = getDouble("machine_limits.min_hatch_spacing_mm", 0.02);

    if (getDouble("hatch_spacing", 0.1) + 1e-6 < minHatchMm) {
        errors.emplace_back("hatch_spacing is below machine_limits.min_hatch_spacing_mm.");
    }

    for (const auto& st : m_buildStyles) {
        if (st.laserPower < 0.0 || st.laserPower > maxPowerW + 1e-6) {
            errors.push_back("Style #" + std::to_string(st.id) + " (" + st.name +
                             "): laserPower exceeds machine_limits.max_laser_power_w.");
        }
        if (st.laserSpeed < 0.0 || st.laserSpeed > maxScanSpd + 1e-6) {
            errors.push_back("Style #" + std::to_string(st.id) + " (" + st.name +
                             "): laserSpeed exceeds machine_limits.max_scan_speed_mm_s.");
        }
        if (st.laserMode != 2 && st.id != 18 && st.laserSpeed <= 0.0) {
            errors.push_back("Style #" + std::to_string(st.id) + " (" + st.name +
                             "): continuous scan style requires laserSpeed > 0 mm/s.");
        }
        if (st.jumpSpeed <= 0.0 || st.jumpSpeed > maxJumpSpd + 1e-6) {
            errors.push_back("Style #" + std::to_string(st.id) + " (" + st.name +
                             "): jumpSpeed must be within (0, max_jump_speed_mm_s].");
        }
        if (st.hatchSpacing > 1e-6 && st.hatchSpacing + 1e-6 < minHatchMm) {
            errors.push_back("Style #" + std::to_string(st.id) + " (" + st.name +
                             "): hatchSpacing is below machine_limits.min_hatch_spacing_mm.");
        }
    }

    return errors;
}

std::vector<std::string> BuildConfig::vedWarnings() const {
    std::vector<std::string> warns;
    const double lt = getDouble("layer_thickness", 0.2);
    const double maxVedWarn = getDouble("machine_limits.max_ved_warn_j_mm3", 350.0);

    for (const auto& st : m_buildStyles) {
        const double ved = st.computeVedJPerMm3(lt);
        if (ved > maxVedWarn) {
            warns.push_back("#" + std::to_string(st.id) + " " + st.name + " (" +
                            formatDoubleFixed(ved, 1) + " J/mm^3)");
        }
    }
    return warns;
}

std::string BuildConfig::toJsoncString(std::string_view headerComment,
                                       const BuildConfigOverrides* partOverrides) const {
    const double lt = getDouble("layer_thickness", 0.2);

    std::set<int> overriddenStyleIds;
    if (partOverrides) {
        for (const auto& kv : *partOverrides) {
            int sid = 0;
            std::string fld;
            if (BuildConfigSchema::parseStyleOverrideKey(kv.first, sid, fld)) {
                overriddenStyleIds.insert(sid);
            }
        }
    }

    std::ostringstream oss;
    oss << "{\n"
        << "  // ===========================================================================\n"
        << "  // "
        << (headerComment.empty()
                ? std::string_view("MarcSLM Unified Master Global DMLS Build & Laser Styles Configuration (JSONC)")
                : headerComment)
        << "\n"
        << "  // Self-contained schema replacing separate marc_build_config.json + styles.json\n"
        << "  // ===========================================================================\n"
        << "  \"printer_id\": " << escapeJsonString(getString("printer_id", "MARC-DMLS-250")) << ",\n"
        << "  \"material_id\": " << escapeJsonString(getString("material_id", "Ti6Al4V")) << ",\n"
        << "  \"min_layer_time_sec\": " << formatDoubleCompact(getDouble("min_layer_time_sec", 0.0), 2) << ",\n\n"
        << "  \"machine_limits\": {\n"
        << "    \"max_laser_power_w\": " << formatDoubleCompact(getDouble("machine_limits.max_laser_power_w", 1000.0), 1) << ",\n"
        << "    \"max_scan_speed_mm_s\": " << formatDoubleCompact(getDouble("machine_limits.max_scan_speed_mm_s", 10000.0), 1) << ",\n"
        << "    \"max_jump_speed_mm_s\": " << formatDoubleCompact(getDouble("machine_limits.max_jump_speed_mm_s", 20000.0), 1) << ",\n"
        << "    \"min_hatch_spacing_mm\": " << formatDoubleCompact(getDouble("machine_limits.min_hatch_spacing_mm", 0.02), 3) << ",\n"
        << "    \"max_ved_warn_j_mm3\": " << formatDoubleCompact(getDouble("machine_limits.max_ved_warn_j_mm3", 350.0), 1) << "\n"
        << "  },\n\n";

    std::string currentBanner;
    for (const auto& spec : BuildConfigSchema::allParameters()) {
        if (isTopHeaderOrMachineLimitKey(spec.key)) {
            continue;
        }

        if (spec.jsoncSectionBanner != currentBanner) {
            if (!currentBanner.empty()) {
                oss << "\n";
            }
            currentBanner = spec.jsoncSectionBanner;
            oss << "  // ===========================================================================\n"
                << "  // " << currentBanner << "\n"
                << "  // ===========================================================================\n";
        }

        const ParamValue val = value(spec.key);
        std::string valLiteral;
        switch (spec.type) {
        case ParamValueType::Bool:
            valLiteral = std::get<bool>(val) ? "true" : "false";
            break;
        case ParamValueType::Int:
            valLiteral = std::to_string(std::get<int>(val));
            break;
        case ParamValueType::Double:
            valLiteral = formatDoubleCompact(std::get<double>(val), spec.decimals);
            break;
        case ParamValueType::EnumString:
        case ParamValueType::FreeString:
            valLiteral = escapeJsonString(std::get<std::string>(val));
            break;
        }

        std::string line = "  " + escapeJsonString(spec.key) + ": " + valLiteral + ",";
        if (line.size() < 40) {
            line.append(40 - line.size(), ' ');
        } else {
            line.push_back(' ');
        }

        const bool isOverridden = (partOverrides != nullptr &&
                                   spec.scope == ParamScope::PerPartOverridable &&
                                   partOverrides->find(spec.key) != partOverrides->end());

        oss << line << "// ";
        if (isOverridden) {
            oss << "[PART OVERRIDE] ";
        } else if (partOverrides != nullptr && spec.scope == ParamScope::GlobalLocked) {
            oss << "[GLOBAL LOCKED] ";
        }
        oss << spec.comment << "\n";
    }

    if (!m_unknownRawLiterals.empty()) {
        oss << "\n  // ===========================================================================\n"
            << "  // ADDITIONAL PASSTHROUGH PARAMETERS\n"
            << "  // ===========================================================================\n";
        for (const auto& kv : m_unknownRawLiterals) {
            oss << "  " << escapeJsonString(kv.first) << ": " << kv.second << ",\n";
        }
    }

    // Emit the 22 embedded DMLS thermal-segment laser & galvo scanner styles ("buildStyles")
    oss << "\n  // ===========================================================================\n"
        << "  // EMBEDDED 22 DMLS THERMAL-SEGMENT LASER & GALVO SCANNER STYLES (.marc v2)\n"
        << "  // Delay units: microseconds (us). SCANLAB RTC [10 us] ticks = us / 10\n"
        << "  //   e.g. jumpDelay 250.0 us -> 25 ticks; markDelay 100.0 us -> 10; polygonDelay 50.0 us -> 5.\n"
        << "  // Per-part configs may override any subset of styles sparsely by \"id\" or \"name\".\n"
        << "  // ===========================================================================\n"
        << "  \"buildStyles\": [\n";

    for (std::size_t i = 0; i < kCanonicalBuildStyleCount; ++i) {
        const LaserBuildStyle& st = m_buildStyles[i];
        const bool more = (i + 1 < kCanonicalBuildStyleCount);

        std::string namePad = escapeJsonString(st.name) + ",";
        if (namePad.size() < 35) namePad.append(35 - namePad.size(), ' ');

        std::string descPad = escapeJsonString(st.description) + ",";
        if (descPad.size() < 34) descPad.append(34 - descPad.size(), ' ');

        std::string idPad = std::to_string(st.id) + ",";
        if (idPad.size() < 3) idPad.append(3 - idPad.size(), ' ');

        oss << "    { \"id\": " << idPad
            << " \"name\": " << namePad
            << " \"description\": " << descPad
            << " \"laserId\": " << st.laserId
            << ", \"laserMode\": " << st.laserMode
            << ", \"laserPower\": " << formatDoubleFixed(st.laserPower, 1)
            << ", \"laserFocus\": " << formatDoubleFixed(st.laserFocus, 2)
            << ", \"laserSpeed\": " << formatDoubleFixed(st.laserSpeed, 1)
            << ", \"hatchSpacing\": " << formatDoubleFixed(st.hatchSpacing, 3)
            << ", \"layerThickness\": " << formatDoubleCompact(lt, 3)
            << ", \"pointDistance\": " << formatDoubleFixed(st.pointDistance, 3)
            << ", \"pointDelay\": " << st.pointDelay
            << ", \"pointExposureTime\": " << st.pointExposureTime
            << ", \"jumpSpeed\": " << formatDoubleFixed(st.jumpSpeed, 1)
            << ", \"jumpDelay\": " << formatDoubleFixed(st.jumpDelay, 1)
            << ", \"markDelay\": " << formatDoubleFixed(st.markDelay, 1)
            << ", \"polygonDelay\": " << formatDoubleFixed(st.polygonDelay, 1)
            << " }" << (more ? "," : "");

        if (overriddenStyleIds.count(st.id) > 0) {
            oss << " // [PART OVERRIDE]";
        }
        oss << "\n";
    }

    oss << "  ]\n"
        << "}\n";
    return oss.str();
}

} // namespace Config
} // namespace MarcSLM
