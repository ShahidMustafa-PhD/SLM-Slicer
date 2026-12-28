#include "core/io/MarcMeshIoContract.hpp"

#include <algorithm>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

#define CHECK(cond, msg)                                         \
    do {                                                         \
        if (!(cond)) {                                           \
            std::cerr << "CHECK FAILED: " << msg << '\n';        \
            return 1;                                            \
        }                                                        \
    } while (0)

namespace {

bool containsToken(const std::vector<std::string>& tokens, const std::string& needle) {
    return std::find(tokens.begin(), tokens.end(), needle) != tokens.end();
}

} // namespace

int main() {
    using namespace MarcSLM::Core::Io;

    // 1. ABI version comparison semantics
    CHECK(kMarcAbiV2_2 == MARC_API_ABI_VERSION,
          "Fallback ABI v2.2 constant must match MarcAPIInterface.h");
    CHECK(isAbiAtLeast(kMarcAbiV2_2, 2, 2), "v2.2 must satisfy >= v2.2");
    CHECK(isAbiAtLeast(kMarcAbiV2_2, 2, 0), "v2.2 must satisfy >= v2.0");
    CHECK(!isAbiAtLeast(kMarcAbiV2_0, 2, 2), "v2.0 must not satisfy >= v2.2");
    CHECK(!isAbiAtLeast((2u << 16) | 1u, 2, 2), "v2.1 must not satisfy >= v2.2");
    CHECK(isAbiAtLeast((3u << 16), 2, 2), "v3.0 must satisfy >= v2.2");
    CHECK(!isAbiAtLeast((1u << 16) | 9u, 2, 0), "v1.9 must not satisfy >= v2.0");

    // 2. 5-format static fallback catalog
    const auto formats = defaultMeshFormatDescriptors();
    CHECK(formats.size() == 5, "Expected 5 canonical format descriptors");
    CHECK(formats[0].format == MARC_MESH_FORMAT_STL && formats[0].primaryExtension == ".stl",
          "STL descriptor mismatch");
    CHECK(formats[1].format == MARC_MESH_FORMAT_OBJ && formats[1].primaryExtension == ".obj",
          "OBJ descriptor mismatch");
    CHECK(formats[2].format == MARC_MESH_FORMAT_AMF && formats[2].primaryExtension == ".amf",
          "AMF descriptor mismatch");
    CHECK(formats[3].format == MARC_MESH_FORMAT_3MF && formats[3].primaryExtension == ".3mf",
          "3MF descriptor mismatch");
    CHECK(formats[4].format == MARC_MESH_FORMAT_POV && formats[4].primaryExtension == ".pov",
          "POV descriptor mismatch");

    CHECK(containsToken(formats[2].extensions, "amf") && containsToken(formats[2].extensions, "amf.xml"),
          "AMF must advertise both .amf and .amf.xml");
    CHECK(containsToken(formats[4].extensions, "pov") && containsToken(formats[4].extensions, "inc"),
          "POV must advertise both .pov and .inc");
    for (const auto& d : formats) {
        CHECK((d.capabilities & MARC_FMT_CAP_IMPORT) != 0u, "Every format must support import: " << d.name);
        CHECK((d.capabilities & MARC_FMT_CAP_EXPORT) != 0u, "Every format must support export: " << d.name);
        CHECK(d.dialogFilter.find("(*") != std::string::npos,
              "Dialog filter must contain a wildcard pattern: " << d.name);
    }
    CHECK((formats[0].capabilities & MARC_FMT_CAP_ASCII_AND_BIN) != 0u, "STL must advertise ASCII+binary");
    CHECK((formats[2].capabilities & MARC_FMT_CAP_COMPRESSED) != 0u, "AMF must advertise compressed packages");
    CHECK((formats[3].capabilities & MARC_FMT_CAP_UNITS) != 0u, "3MF must advertise embedded units");
    CHECK((formats[3].capabilities & MARC_FMT_CAP_MULTI_OBJECT) != 0u, "3MF must advertise multi-object");

    // 3. Dialog filters
    const std::string combined = defaultCombinedOpenFilter();
    for (const char* ext : {"*.stl", "*.obj", "*.amf", "*.3mf", "*.pov", "*.inc"}) {
        CHECK(combined.find(ext) != std::string::npos, "Combined filter missing " << ext);
    }
    CHECK(combined.find("All Files (*)") != std::string::npos, "Combined filter must end with All Files");
    const std::string stlOnly = stlOnlyOpenFilter();
    CHECK(stlOnly.find("*.stl") != std::string::npos, "STL-only filter must include *.stl");
    CHECK(stlOnly.find("*.obj") == std::string::npos, "STL-only filter must not include *.obj");

    // 4. CSV extension parsing
    CHECK(parseExtensionsCsv(nullptr).empty(), "null CSV must yield empty list");
    CHECK(parseExtensionsCsv("").empty(), "empty CSV must yield empty list");
    CHECK(parseExtensionsCsv(";;, ").empty(), "separator-only CSV must yield empty list");
    const auto amfExts = parseExtensionsCsv("amf;amf.xml");
    CHECK(amfExts.size() == 2 && amfExts[0] == "amf" && amfExts[1] == "amf.xml",
          "AMF extension CSV parse mismatch");
    const auto messyExts = parseExtensionsCsv(" *.STL; .OBJ , ; 3MF ");
    CHECK(messyExts.size() == 3 && messyExts[0] == "stl" && messyExts[1] == "obj" && messyExts[2] == "3mf",
          "Messy extension CSV must be lowercased and stripped");

    // 5. Extension inference
    CHECK(inferFormatFromPath("C:/Models/part.STL") == MARC_MESH_FORMAT_STL, "uppercase .STL inference");
    CHECK(inferFormatFromPath("part.obj") == MARC_MESH_FORMAT_OBJ, ".obj inference");
    CHECK(inferFormatFromPath("part.amf") == MARC_MESH_FORMAT_AMF, ".amf inference");
    CHECK(inferFormatFromPath("part.amf.xml") == MARC_MESH_FORMAT_AMF, ".amf.xml must map to AMF");
    CHECK(inferFormatFromPath("part.xml") == MARC_MESH_FORMAT_AUTO, ".xml alone is not a mesh format");
    CHECK(inferFormatFromPath("part.3mf") == MARC_MESH_FORMAT_3MF, ".3mf inference");
    CHECK(inferFormatFromPath("part.pov") == MARC_MESH_FORMAT_POV, ".pov inference");
    CHECK(inferFormatFromPath("part.inc") == MARC_MESH_FORMAT_POV, ".inc inference");
    CHECK(inferFormatFromPath("C:/dir.with.dots/part") == MARC_MESH_FORMAT_AUTO,
          "Directory dots must not be treated as an extension");
    CHECK(inferFormatFromPath("") == MARC_MESH_FORMAT_AUTO, "Empty path must be AUTO");

    // 6. Extension/content mismatch warnings
    CHECK(isFormatExtensionMismatched("part.stl", MARC_MESH_FORMAT_OBJ),
          "OBJ content in a .stl file must be flagged");
    CHECK(!isFormatExtensionMismatched("part.obj", MARC_MESH_FORMAT_OBJ),
          "OBJ content in a .obj file must not be flagged");
    CHECK(!isFormatExtensionMismatched("part.stl", MARC_MESH_FORMAT_AUTO),
          "AUTO detected format must never be flagged");
    CHECK(!isFormatExtensionMismatched("part.unknown", MARC_MESH_FORMAT_OBJ),
          "Unknown extension must not be flagged");
    CHECK(isFormatExtensionMismatched("part.pov", MARC_MESH_FORMAT_3MF),
          "3MF content in a .pov file must be flagged");
    CHECK(!isFormatExtensionMismatched("part.amf.xml", MARC_MESH_FORMAT_AMF),
          ".amf.xml must match AMF content");

    // 7. Labels, diagnostics & error mapping
    CHECK(std::strcmp(formatShortName(MARC_MESH_FORMAT_3MF), "3MF") == 0, "3MF short name");
    CHECK(std::strcmp(formatShortName(MARC_MESH_FORMAT_AUTO), "Auto") == 0, "AUTO short name");
    CHECK(std::strcmp(formatPrimaryExtension(MARC_MESH_FORMAT_POV), ".pov") == 0, "POV primary extension");
    CHECK(std::strcmp(formatPrimaryExtension(MARC_MESH_FORMAT_AUTO), "") == 0, "AUTO primary extension");
    CHECK(std::string(povAxisModeLabel(MARC_POV_AXIS_PRESERVE_XYZ)).find("Preserve") != std::string::npos,
          "Preserve XYZ label");
    CHECK(std::string(povAxisModeLabel(MARC_POV_AXIS_LH_YUP_TO_RH_ZUP)).find("LH Y-Up") != std::string::npos,
          "LH Y-Up label");
    CHECK(std::strcmp(ioStageLabel(MARC_IO_STAGE_SNIFFING), "Sniffing Format") == 0, "stage 0 label");
    CHECK(std::strcmp(ioStageLabel(MARC_IO_STAGE_FINALIZING), "Finalizing Atomic Write") == 0,
          "stage 5 label");
    CHECK(std::strcmp(ioStageLabel(static_cast<MarcIOStage>(99)), "Processing") == 0,
          "unknown stage label fallback");

    CHECK(std::strcmp(diagnosticCodeName(MARC_DIAG_FORMAT_MISMATCH), "FORMAT_MISMATCH") == 0,
          "diagnostic name 2004");
    CHECK(std::strcmp(diagnosticCodeName(MARC_DIAG_POV_UNSUPPORTED_CONSTRUCT),
                      "POV_UNSUPPORTED_CONSTRUCT") == 0,
          "diagnostic name 2001");
    CHECK(std::strcmp(diagnosticCodeName(static_cast<MarcIODiagnosticCode>(4242)), "DIAGNOSTIC") == 0,
          "unknown diagnostic name fallback");
    CHECK(describeDiagnostic(MARC_DIAG_MESH_REPAIRED, "DLL detail") == "DLL detail",
          "DLL diagnostic message must win over fallback text");
    CHECK(!describeDiagnostic(MARC_DIAG_CORRUPT_OR_EMPTY_GEOMETRY, nullptr).empty(),
          "known diagnostics need fallback text");
    CHECK(describeDiagnostic(MARC_DIAG_NONE, nullptr).empty(), "NONE diagnostic must be empty");
    CHECK(describeDiagnostic(MARC_DIAG_NONE, "explicit") == "explicit",
          "DLL message must still be returned for NONE");

    CHECK(describeErrorCode(MARC_S_OK, nullptr) == "Succeeded", "MARC_S_OK description");
    CHECK(describeErrorCode(static_cast<MarcErrorCode>(MARC_E_CANCELLED), nullptr).find("cancel") !=
              std::string::npos,
          "cancelled description");
    CHECK(describeErrorCode(static_cast<MarcErrorCode>(MARC_E_INVALID), nullptr).find("Invalid") !=
              std::string::npos,
          "invalid description");
    const std::string withDetail = describeErrorCode(static_cast<MarcErrorCode>(MARC_E_FAIL), "disk full");
    CHECK(withDetail.find("disk full") != std::string::npos, "error detail must be appended");
    const std::string unknownCode = describeErrorCode(static_cast<MarcErrorCode>(0x80001234), nullptr);
    CHECK(unknownCode.find("0x") != std::string::npos, "unknown error must include hex code");

    // 8. ModelSpecV3Batch pointer-lifetime & flag invariants
    ModelSpecV3Batch batch;
    CHECK(batch.asArray().models == nullptr && batch.asArray().count == 0,
          "Default batch must expose an empty array");

    std::vector<ModelSpecV3Input> inputs;
    {
        ModelSpecV3Input in;
        in.modelId = 7;
        in.pathUtf8 = "C:/Models/Calibration part.stl";
        in.buildConfigUtf8 = "";
        in.xpos = 12.5;
        in.ypos = -4.25;
        in.zpos = 3.0;
        in.rollRad = 0.1;
        in.pitchRad = -0.2;
        in.yawRad = 0.3;
        in.scale = 1.25;
        in.generateSupports = true;
        in.hasPerPartConfig = false;
        in.inputFormat = MARC_MESH_FORMAT_STL;
        in.povAxisMode = MARC_POV_AXIS_PRESERVE_XYZ;
        in.unitScaleOverride = 0.0;
        inputs.push_back(in);
    }
    {
        ModelSpecV3Input in;
        in.modelId = 8;
        in.pathUtf8 = "a"; // SSO-length path shared by 64 stress entries below
        in.buildConfigUtf8 = "/tmp/part_cfg.json";
        in.generateSupports = false;
        in.hasPerPartConfig = true;
        in.inputFormat = MARC_MESH_FORMAT_POV;
        in.povAxisMode = MARC_POV_AXIS_LH_YUP_TO_RH_ZUP;
        in.unitScaleOverride = 25.4;
        inputs.push_back(in);
    }
    {
        ModelSpecV3Input in;
        in.modelId = 9;
        in.pathUtf8 = "C:/Models/\xE6\xA8\xA1\xE5\x9E\x8B.3mf"; // UTF-8 non-ASCII filename
        in.generateSupports = true;
        in.hasPerPartConfig = false;
        in.inputFormat = MARC_MESH_FORMAT_3MF;
        inputs.push_back(in);
    }

    batch.populate(inputs, MARC_PLACEMENT_GUI_EXPLICIT_XYZ);
    const MarcModelSpecArrayV3 arr = batch.asArray();
    CHECK(arr.count == inputs.size(), "Batch array count mismatch");
    CHECK(arr.models == batch.specs.data(), "Batch array must point at pinned specs storage");
    for (std::size_t i = 0; i < inputs.size(); ++i) {
        const MarcModelSpecV3& s = arr.models[i];
        const ModelSpecV3Input& in = inputs[i];
        CHECK(s.struct_size == sizeof(MarcModelSpecV3), "struct_size must equal sizeof(MarcModelSpecV3)");
        CHECK(s.model_id == in.modelId, "model_id mismatch at index " << i);
        CHECK(s.path_utf8 == batch.pathStorage[i].c_str(),
              "path_utf8 must reference pinned path storage at index " << i);
        CHECK(std::strcmp(s.path_utf8, in.pathUtf8.c_str()) == 0, "path content mismatch at index " << i);
        if (in.buildConfigUtf8.empty()) {
            CHECK(s.buildconfig_utf8 == nullptr, "Empty per-part config must map to nullptr");
        } else {
            CHECK(s.buildconfig_utf8 == batch.configStorage[i].c_str(),
                  "buildconfig_utf8 must reference pinned config storage at index " << i);
            CHECK(std::strcmp(s.buildconfig_utf8, in.buildConfigUtf8.c_str()) == 0,
                  "config content mismatch at index " << i);
        }
        CHECK(s.xpos == in.xpos && s.ypos == in.ypos && s.zpos == in.zpos,
              "Position fields must be copied verbatim");
        CHECK(s.roll == in.rollRad && s.pitch == in.pitchRad && s.yaw == in.yawRad,
              "Rotation fields must be copied verbatim");
        CHECK(s.scale == in.scale, "Scale must be copied verbatim");
        CHECK((s.flags & MARC_MODEL_FLAG_EXPLICIT_XYZ) != 0,
              "GUI Explicit XYZ must set EXPLICIT_XYZ flag");
        CHECK((s.flags & MARC_MODEL_FLAG_OVERRIDE_ANCHORS) != 0,
              "GUI Explicit XYZ must set OVERRIDE_ANCHORS flag");
        CHECK(((s.flags & MARC_MODEL_FLAG_GENERATE_SUPPORT) != 0) == in.generateSupports,
              "GENERATE_SUPPORT flag mismatch at index " << i);
        CHECK(((s.flags & MARC_MODEL_FLAG_HAS_PER_PART_CONFIG) != 0) == in.hasPerPartConfig,
              "HAS_PER_PART_CONFIG flag mismatch at index " << i);
        CHECK(s.input_format == in.inputFormat, "input_format mismatch at index " << i);
        CHECK(s.pov_axis_mode == in.povAxisMode, "pov_axis_mode mismatch at index " << i);
        CHECK(s.unit_scale_override == in.unitScaleOverride,
              "unit_scale_override mismatch at index " << i);
    }

    // Auto-arrange placement must clear explicit placement flags
    ModelSpecV3Batch autoBatch;
    autoBatch.populate(std::vector<ModelSpecV3Input>{inputs[0]}, MARC_PLACEMENT_AUTO_ARRANGE);
    CHECK(autoBatch.asArray().count == 1, "Auto-arrange batch must contain 1 spec");
    const MarcModelSpecV3& autoSpec = autoBatch.specs[0];
    CHECK((autoSpec.flags & (MARC_MODEL_FLAG_EXPLICIT_XYZ | MARC_MODEL_FLAG_OVERRIDE_ANCHORS)) == 0,
          "AUTO_ARRANGE must not set explicit placement flags");
    CHECK((autoSpec.flags & MARC_MODEL_FLAG_GENERATE_SUPPORT) != 0,
          "Support flag must be preserved under AUTO_ARRANGE");

    // SSO stress: many 1-4 byte paths must not invalidate earlier c_str() pointers
    ModelSpecV3Batch stress;
    std::vector<ModelSpecV3Input> many;
    many.reserve(64);
    for (int i = 0; i < 64; ++i) {
        ModelSpecV3Input in;
        in.modelId = 100 + i;
        in.pathUtf8 = std::string(1, static_cast<char>('a' + (i % 26))) + ".stl";
        in.buildConfigUtf8 =
            (i % 2 == 0) ? (std::string("c") + std::to_string(i) + ".json") : std::string();
        in.generateSupports = (i % 3 != 0);
        in.hasPerPartConfig = (i % 2 == 0);
        many.push_back(in);
    }
    stress.populate(many, MARC_PLACEMENT_GUI_EXPLICIT_XYZ);
    CHECK(stress.asArray().count == many.size(), "Stress batch count mismatch");
    for (std::size_t i = 0; i < many.size(); ++i) {
        CHECK(stress.specs[i].path_utf8 == stress.pathStorage[i].c_str(),
              "SSO path pointer relocated at index " << i);
        CHECK(std::string(stress.specs[i].path_utf8) == many[i].pathUtf8,
              "SSO path content mismatch at index " << i);
    }

    // Re-populating with zero inputs must reset the exposed array
    stress.populate(std::vector<ModelSpecV3Input>{}, MARC_PLACEMENT_GUI_EXPLICIT_XYZ);
    CHECK(stress.asArray().models == nullptr && stress.asArray().count == 0,
          "Empty populate must reset the exposed array");
    return 0;
}
