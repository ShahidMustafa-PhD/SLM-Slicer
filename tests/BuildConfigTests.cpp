#include "core/config/BuildConfig.hpp"
#include "core/config/BuildConfigSchema.hpp"
#include "core/config/JsoncStripper.hpp"

#include <cmath>
#include <iostream>
#include <string>

#define CHECK(cond, msg)                                         \
    do {                                                         \
        if (!(cond)) {                                           \
            std::cerr << "CHECK FAILED: " << msg << '\n';        \
            return 1;                                            \
        }                                                        \
    } while (0)

int main() {
    using namespace MarcSLM::Config;

    // 1. Schema coverage (scalar keys) and discarded legacy keys
    const auto& specs = BuildConfigSchema::allParameters();
    CHECK(specs.size() == 89, "Expected 89 scalar schema parameters, got " << specs.size());
    CHECK(BuildConfigSchema::isDiscardedLegacyKey("anchors"), "anchors must be discarded");
    CHECK(BuildConfigSchema::isDiscardedLegacyKey("support_laser_power"), "support_laser_power superseded by buildStyles");
    CHECK(BuildConfigSchema::findParameter("anchors") == nullptr, "anchors must not be in schema");
    CHECK(BuildConfigSchema::findParameter("machine_limits.max_laser_power_w") != nullptr, "machine limits missing");

    // 2. 22 canonical laser styles
    CHECK(BuildConfigSchema::defaultBuildStyles().size() == 22, "Expected 22 canonical styles");
    for (int id = 1; id <= 22; ++id) {
        const LaserBuildStyle* st = BuildConfigSchema::findDefaultBuildStyle(id);
        CHECK(st && st->id == id, "style id mismatch " << id);
    }
    CHECK(BuildConfigSchema::findDefaultBuildStyleByName("coresnormalhatch") == nullptr, "bad name must not resolve");
    const LaserBuildStyle* nh = BuildConfigSchema::findDefaultBuildStyleByName("corenormalhatch");
    CHECK(nh && nh->id == 8 && std::abs(nh->laserPower - 200.0) < 1e-9 && std::abs(nh->laserSpeed - 1000.0) < 1e-9,
          "CoreNormalHatch defaults mismatch");
    const LaserBuildStyle* pt = BuildConfigSchema::findDefaultBuildStyle(18);
    CHECK(pt && pt->laserMode == 2 && pt->laserSpeed == 0.0 && pt->pointExposureTime == 150, "PointSequence defaults");

    // 3. Defaults
    BuildConfig globalCfg;
    CHECK(std::abs(globalCfg.getDouble("layer_thickness") - 0.2) < 1e-9, "layer_thickness default");
    CHECK(globalCfg.getString("support_pillar_shape") == "cylinder", "support_pillar_shape default");
    CHECK(globalCfg.getString("support_type") == "pillar", "support_type default");
    CHECK(globalCfg.getString("material_id") == "Ti6Al4V", "material_id default");
    CHECK(std::abs(globalCfg.getDouble("machine_limits.max_ved_warn_j_mm3") - 350.0) < 1e-9, "ved warn default");
    CHECK(globalCfg.getInt("fill_density") == 100, "fill_density default");

    // VED: P / (v * h * t) = 200 / (1000 * 0.1 * 0.2) = 10 J/mm^3
    CHECK(std::abs(globalCfg.findBuildStyle(8)->computeVedJPerMm3(0.2) - 10.0) < 1e-9, "VED formula");
    CHECK(std::abs(globalCfg.findBuildStyle(18)->computePointEnergyMj() - 12.0) < 1e-9, "Point energy = 80W*150us = 12 mJ");

    // 4. Per-part overrides: scalar + sparse laser-style fields; locked keys ignored
    BuildConfigOverrides partOv;
    partOv["layer_thickness"] = 0.05;                                   // GlobalLocked -> ignored
    partOv["machine_limits.max_laser_power_w"] = 50.0;                  // GlobalLocked -> ignored
    partOv["printer_id"] = std::string("HACK");                         // GlobalLocked -> ignored
    partOv["anchors"] = 25.0;                                           // discarded -> ignored
    partOv["hatch_spacing"] = 0.08;                                     // overridable
    partOv["scan_strategy"] = std::string("stripes");                   // overridable
    partOv["buildStyles.8.laserPower"] = 240.0;                         // CoreNormalHatch power
    partOv["buildStyles.8.laserSpeed"] = 1200.0;
    partOv["buildStyles.16.jumpDelay"] = 300.0;                         // SupportContourVolume galvo delay
    partOv["buildStyles.99.laserPower"] = 100.0;                        // invalid id -> ignored
    partOv["buildStyles.8.bogusField"] = 1.0;                           // invalid field -> ignored

    const BuildConfig eff = BuildConfig::resolveForPart(globalCfg, partOv);
    CHECK(std::abs(eff.getDouble("layer_thickness") - 0.2) < 1e-9, "locked layer_thickness overridden");
    CHECK(std::abs(eff.getDouble("machine_limits.max_laser_power_w") - 1000.0) < 1e-9, "locked machine limit overridden");
    CHECK(eff.getString("printer_id") == "MARC-DMLS-250", "locked printer_id overridden");
    CHECK(std::abs(eff.getDouble("hatch_spacing") - 0.08) < 1e-9, "hatch override");
    CHECK(eff.getString("scan_strategy") == "stripes", "scan_strategy override");
    CHECK(std::abs(eff.findBuildStyle(8)->laserPower - 240.0) < 1e-9, "style 8 power override");
    CHECK(std::abs(eff.findBuildStyle(8)->laserSpeed - 1200.0) < 1e-9, "style 8 speed override");
    CHECK(std::abs(eff.findBuildStyle(16)->jumpDelay - 300.0) < 1e-9, "style 16 jumpDelay override");
    CHECK(std::abs(eff.findBuildStyle(7)->laserPower - 190.0) < 1e-9, "untouched style must inherit global");
    // Global config must not be mutated by resolution
    CHECK(std::abs(globalCfg.findBuildStyle(8)->laserPower - 200.0) < 1e-9, "global mutated by resolve");

    // Layer thickness propagation: changing global value reaches every style and every part
    globalCfg.setValue("layer_thickness", 0.04);
    const BuildConfig eff2 = BuildConfig::resolveForPart(globalCfg, partOv);
    CHECK(std::abs(eff2.getDouble("layer_thickness") - 0.04) < 1e-9, "layer_thickness propagation");
    for (const auto& st : eff2.buildStyles()) {
        CHECK(std::abs(st.layerThickness - 0.04) < 1e-9, "style layerThickness not synced for #" << st.id);
    }

    // 5. sanitizeOverrides
    BuildConfig::sanitizeOverrides(partOv, &globalCfg);
    CHECK(partOv.find("layer_thickness") == partOv.end(), "locked key survived sanitize");
    CHECK(partOv.find("buildStyles.99.laserPower") == partOv.end(), "invalid style id survived");
    CHECK(partOv.find("buildStyles.8.bogusField") == partOv.end(), "invalid style field survived");
    CHECK(partOv.size() == 5, "Expected 5 valid overrides, got " << partOv.size());

    // 6. Validation: support geometry, machine limits
    BuildConfig bad;
    bad.setValue("support_pillar_diameter", 0.8);
    bad.setValue("support_min_pillar_diameter", 1.2);
    CHECK(!bad.validate().empty(), "support diameter invariant not detected");

    BuildConfig overPower;
    overPower.setBuildStyleField(8, "laserPower", 900.0);
    CHECK(overPower.validate().empty(), "900 W within 1000 W limit must validate");
    overPower.setValue("machine_limits.max_laser_power_w", 500.0);
    CHECK(!overPower.validate().empty(), "power above machine limit must fail validation");

    BuildConfig hot;
    hot.setBuildStyleField(8, "laserPower", 600.0);
    hot.setBuildStyleField(8, "laserSpeed", 50.0); // 600 / (50 * 0.1 * 0.2) = 600 J/mm^3 > 350
    CHECK(!hot.vedWarnings().empty(), "VED warning expected");

    // 7. JSONC round-trip: comments present, strips cleanly, contains 22 styles, no discarded keys
    BuildConfigOverrides ovForText;
    ovForText["buildStyles.8.laserPower"] = 240.0;
    ovForText["hatch_spacing"] = 0.08;
    const BuildConfig partCfg = BuildConfig::resolveForPart(BuildConfig{}, ovForText);
    const std::string jsonc = partCfg.toJsoncString("Part #1 Custom DMLS Config", &ovForText);

    CHECK(jsonc.find("\"buildStyles\"") != std::string::npos, "buildStyles missing");
    CHECK(jsonc.find("\"machine_limits\"") != std::string::npos, "machine_limits missing");
    CHECK(jsonc.find("[PART OVERRIDE]") != std::string::npos, "override tag missing");
    CHECK(jsonc.find("\"anchors\"") == std::string::npos, "discarded anchors leaked");
    CHECK(jsonc.find("\"support_laser_power\"") == std::string::npos, "discarded support_laser_power leaked");

    std::size_t styleCount = 0;
    for (std::size_t pos = jsonc.find("\"laserMode\""); pos != std::string::npos;
         pos = jsonc.find("\"laserMode\"", pos + 1)) {
        ++styleCount;
    }
    CHECK(styleCount == 22, "Expected 22 emitted styles, got " << styleCount);

    const std::string stripped = JsoncStripper::stripComments(jsonc);
    CHECK(stripped.find("//") == std::string::npos, "comments not stripped");
    CHECK(stripped.find("\"laserPower\": 240.0") != std::string::npos, "overridden style power not emitted");
    CHECK(stripped.find("\"hatch_spacing\": 0.08") != std::string::npos, "overridden hatch not emitted");

    return 0;
}
