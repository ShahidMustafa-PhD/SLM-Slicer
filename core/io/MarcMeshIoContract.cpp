#include "MarcMeshIoContract.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <sstream>

namespace MarcSLM {
namespace Core {
namespace Io {

namespace {

std::string toLowerAscii(std::string s) {
    for (char& ch : s) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return s;
}

bool endsWith(const std::string& haystack, const std::string& suffix) {
    if (suffix.size() > haystack.size()) {
        return false;
    }
    return std::equal(suffix.rbegin(), suffix.rend(), haystack.rbegin());
}

} // namespace

std::vector<MeshFormatDescriptor> defaultMeshFormatDescriptors() {
    std::vector<MeshFormatDescriptor> list;
    list.reserve(5);

    list.push_back(MeshFormatDescriptor{
        MARC_MESH_FORMAT_STL,
        MARC_FMT_CAP_IMPORT | MARC_FMT_CAP_EXPORT | MARC_FMT_CAP_ASCII_AND_BIN,
        "STL",
        ".stl",
        {"stl"},
        "Stereolithography STL (*.stl)"
    });
    list.push_back(MeshFormatDescriptor{
        MARC_MESH_FORMAT_OBJ,
        MARC_FMT_CAP_IMPORT | MARC_FMT_CAP_EXPORT | MARC_FMT_CAP_MULTI_OBJECT,
        "OBJ",
        ".obj",
        {"obj"},
        "Wavefront OBJ (*.obj)"
    });
    list.push_back(MeshFormatDescriptor{
        MARC_MESH_FORMAT_AMF,
        MARC_FMT_CAP_IMPORT | MARC_FMT_CAP_EXPORT | MARC_FMT_CAP_MULTI_OBJECT |
            MARC_FMT_CAP_UNITS | MARC_FMT_CAP_COMPRESSED,
        "AMF",
        ".amf",
        {"amf", "amf.xml"},
        "ISO/ASTM 52915 AMF (*.amf *.amf.xml)"
    });
    list.push_back(MeshFormatDescriptor{
        MARC_MESH_FORMAT_3MF,
        MARC_FMT_CAP_IMPORT | MARC_FMT_CAP_EXPORT | MARC_FMT_CAP_MULTI_OBJECT |
            MARC_FMT_CAP_UNITS | MARC_FMT_CAP_COMPRESSED,
        "3MF",
        ".3mf",
        {"3mf"},
        "3D Manufacturing Format (*.3mf)"
    });
    list.push_back(MeshFormatDescriptor{
        MARC_MESH_FORMAT_POV,
        MARC_FMT_CAP_IMPORT | MARC_FMT_CAP_EXPORT | MARC_FMT_CAP_MULTI_OBJECT,
        "POV",
        ".pov",
        {"pov", "inc"},
        "POV-Ray Mesh (*.pov *.inc)"
    });
    return list;
}

std::string defaultCombinedOpenFilter() {
    return "All Supported 3D Models (*.stl *.obj *.amf *.amf.xml *.3mf *.pov *.inc);;"
           "Stereolithography STL (*.stl);;"
           "Wavefront OBJ (*.obj);;"
           "ISO/ASTM 52915 AMF (*.amf *.amf.xml);;"
           "3D Manufacturing Format (*.3mf);;"
           "POV-Ray Mesh (*.pov *.inc);;"
           "All Files (*)";
}

std::string stlOnlyOpenFilter() {
    return "Stereolithography STL (*.stl);;All Files (*)";
}

std::vector<std::string> parseExtensionsCsv(const char* csv) {
    std::vector<std::string> out;
    if (!csv || csv[0] == '\0') {
        return out;
    }
    std::string token;
    for (const char* p = csv; ; ++p) {
        const char ch = *p;
        if (ch == ';' || ch == ',' || ch == '\0') {
            std::string cleaned = toLowerAscii(token);
            while (!cleaned.empty() && (cleaned.front() == ' ' || cleaned.front() == '.' || cleaned.front() == '*')) {
                cleaned.erase(cleaned.begin());
            }
            while (!cleaned.empty() && cleaned.back() == ' ') {
                cleaned.pop_back();
            }
            if (!cleaned.empty()) {
                out.push_back(std::move(cleaned));
            }
            token.clear();
            if (ch == '\0') {
                break;
            }
        } else {
            token.push_back(ch);
        }
    }
    return out;
}

MarcMeshFormat inferFormatFromPath(const std::string& filePath) {
    const std::string lower = toLowerAscii(filePath);
    if (endsWith(lower, ".amf.xml") || endsWith(lower, ".amf")) {
        return MARC_MESH_FORMAT_AMF;
    }
    if (endsWith(lower, ".stl")) {
        return MARC_MESH_FORMAT_STL;
    }
    if (endsWith(lower, ".obj")) {
        return MARC_MESH_FORMAT_OBJ;
    }
    if (endsWith(lower, ".3mf")) {
        return MARC_MESH_FORMAT_3MF;
    }
    if (endsWith(lower, ".pov") || endsWith(lower, ".inc")) {
        return MARC_MESH_FORMAT_POV;
    }
    return MARC_MESH_FORMAT_AUTO;
}

bool isFormatExtensionMismatched(const std::string& filePath, MarcMeshFormat detectedFormat) {
    if (detectedFormat == MARC_MESH_FORMAT_AUTO) {
        return false;
    }
    const MarcMeshFormat extFmt = inferFormatFromPath(filePath);
    if (extFmt == MARC_MESH_FORMAT_AUTO) {
        return false;
    }
    return extFmt != detectedFormat;
}

const char* formatShortName(MarcMeshFormat format) noexcept {
    switch (format) {
    case MARC_MESH_FORMAT_STL:  return "STL";
    case MARC_MESH_FORMAT_OBJ:  return "OBJ";
    case MARC_MESH_FORMAT_AMF:  return "AMF";
    case MARC_MESH_FORMAT_3MF:  return "3MF";
    case MARC_MESH_FORMAT_POV:  return "POV";
    case MARC_MESH_FORMAT_AUTO:
    default:                    return "Auto";
    }
}

const char* formatDisplayName(MarcMeshFormat format) noexcept {
    switch (format) {
    case MARC_MESH_FORMAT_STL:  return "Stereolithography (STL)";
    case MARC_MESH_FORMAT_OBJ:  return "Wavefront OBJ";
    case MARC_MESH_FORMAT_AMF:  return "ISO/ASTM 52915 AMF";
    case MARC_MESH_FORMAT_3MF:  return "3D Manufacturing Format (3MF)";
    case MARC_MESH_FORMAT_POV:  return "POV-Ray Mesh (mesh / mesh2)";
    case MARC_MESH_FORMAT_AUTO:
    default:                    return "Auto-Detect";
    }
}

const char* formatPrimaryExtension(MarcMeshFormat format) noexcept {
    switch (format) {
    case MARC_MESH_FORMAT_STL:  return ".stl";
    case MARC_MESH_FORMAT_OBJ:  return ".obj";
    case MARC_MESH_FORMAT_AMF:  return ".amf";
    case MARC_MESH_FORMAT_3MF:  return ".3mf";
    case MARC_MESH_FORMAT_POV:  return ".pov";
    case MARC_MESH_FORMAT_AUTO:
    default:                    return "";
    }
}

const char* povAxisModeLabel(MarcPovAxisMode mode) noexcept {
    switch (mode) {
    case MARC_POV_AXIS_LH_YUP_TO_RH_ZUP:
        return "POV LH Y-Up <-> AM RH Z-Up (Swap Y/Z & Flip Winding)";
    case MARC_POV_AXIS_PRESERVE_XYZ:
    default:
        return "Preserve XYZ Coordinates Verbatim";
    }
}

const char* ioStageLabel(MarcIOStage stage) noexcept {
    switch (stage) {
    case MARC_IO_STAGE_SNIFFING:     return "Sniffing Format";
    case MARC_IO_STAGE_PARSING:      return "Parsing Geometry";
    case MARC_IO_STAGE_TRANSFORMING: return "Transforming Coordinates";
    case MARC_IO_STAGE_VALIDATING:   return "Validating Topology";
    case MARC_IO_STAGE_SERIALIZING:  return "Serializing Output";
    case MARC_IO_STAGE_FINALIZING:   return "Finalizing Atomic Write";
    default:                         return "Processing";
    }
}

const char* diagnosticCodeName(MarcIODiagnosticCode code) noexcept {
    switch (code) {
    case MARC_DIAG_NONE:                      return "NONE";
    case MARC_DIAG_LOSSY_METADATA_DROPPED:    return "LOSSY_METADATA_DROPPED";
    case MARC_DIAG_UNIT_ASSUMED_MM:           return "UNIT_ASSUMED_MM";
    case MARC_DIAG_DEGENERATE_TRIANGLES:      return "DEGENERATE_TRIANGLES";
    case MARC_DIAG_MESH_REPAIRED:             return "MESH_REPAIRED";
    case MARC_DIAG_POV_UNSUPPORTED_CONSTRUCT: return "POV_UNSUPPORTED_CONSTRUCT";
    case MARC_DIAG_ZIP_LIMIT_EXCEEDED:        return "ZIP_LIMIT_EXCEEDED";
    case MARC_DIAG_PERMISSION_DENIED:         return "PERMISSION_DENIED";
    case MARC_DIAG_FORMAT_MISMATCH:           return "FORMAT_MISMATCH";
    case MARC_DIAG_CORRUPT_OR_EMPTY_GEOMETRY: return "CORRUPT_OR_EMPTY_GEOMETRY";
    default:                                  return "DIAGNOSTIC";
    }
}

std::string describeDiagnostic(MarcIODiagnosticCode code, const char* dllMessage) {
    if (dllMessage && dllMessage[0] != '\0') {
        return std::string(dllMessage);
    }
    switch (code) {
    case MARC_DIAG_LOSSY_METADATA_DROPPED:
        return "Non-geometric metadata (materials, colors, or vertex normals) was dropped in target format.";
    case MARC_DIAG_UNIT_ASSUMED_MM:
        return "Source file declared no explicit physical unit; coordinates assumed in millimeters (mm).";
    case MARC_DIAG_DEGENERATE_TRIANGLES:
        return "Degenerate or zero-area triangles were skipped during mesh ingestion.";
    case MARC_DIAG_MESH_REPAIRED:
        return "Non-manifold edges or inconsistent triangle windings were repaired automatically.";
    case MARC_DIAG_POV_UNSUPPORTED_CONSTRUCT:
        return "POV-Ray scene contains unsupported CSG or procedural primitives (only explicit mesh / mesh2 blocks are supported).";
    case MARC_DIAG_ZIP_LIMIT_EXCEEDED:
        return "Compressed package (3MF/AMF) exceeded archive safety expansion limits.";
    case MARC_DIAG_PERMISSION_DENIED:
        return "File system permission denied while reading source or writing target file.";
    case MARC_DIAG_FORMAT_MISMATCH:
        return "File magic bytes do not match its filename extension.";
    case MARC_DIAG_CORRUPT_OR_EMPTY_GEOMETRY:
        return "Mesh file is corrupt, truncated, or contains zero valid triangles.";
    case MARC_DIAG_NONE:
    default:
        return {};
    }
}

std::string describeErrorCode(MarcErrorCode code, const char* dllLastError) {
    std::string detail = (dllLastError && dllLastError[0] != '\0') ? std::string(dllLastError) : std::string();

    const char* label = "Operation failed";
    if (code == MARC_S_OK) {
        return "Succeeded";
    } else if (code == static_cast<MarcErrorCode>(MARC_E_CANCELLED)) {
        label = "Operation cancelled by user";
    } else if (code == static_cast<MarcErrorCode>(MARC_E_INVALID)) {
        label = "Invalid argument or unsupported format option";
    } else if (code == static_cast<MarcErrorCode>(MARC_E_NOTIMPL)) {
        label = "Feature not implemented in loaded slicer DLL";
    } else if (code == static_cast<MarcErrorCode>(MARC_E_BUFFER_TOO_SMALL)) {
        label = "Path or output buffer exceeded capacity";
    } else if (code == static_cast<MarcErrorCode>(MARC_E_OUT_OF_BOUNDS)) {
        label = "Model index or geometry out of bounds";
    } else if (code == static_cast<MarcErrorCode>(MARC_E_FAIL)) {
        label = "Slicer DLL reported an execution error";
    }

    if (detail.empty()) {
        std::ostringstream oss;
        oss << label << " (0x" << std::hex << static_cast<std::uint32_t>(code) << ")";
        return oss.str();
    }
    return std::string(label) + ": " + detail;
}

void ModelSpecV3Batch::populate(const std::vector<ModelSpecV3Input>& inputs,
                                MarcPlacementMode placementMode) {
    pathStorage.clear();
    configStorage.clear();
    specs.clear();

    const std::size_t n = inputs.size();
    if (n == 0) {
        return;
    }

    // Reserve exact capacity upfront so std::string instances never reallocate or relocate
    pathStorage.reserve(n);
    configStorage.reserve(n);
    specs.resize(n);

    for (std::size_t i = 0; i < n; ++i) {
        const ModelSpecV3Input& in = inputs[i];
        pathStorage.push_back(in.pathUtf8);
        configStorage.push_back(in.buildConfigUtf8);

        MarcModelSpecV3& s = specs[i];
        std::memset(&s, 0, sizeof(MarcModelSpecV3));
        s.struct_size         = static_cast<std::uint32_t>(sizeof(MarcModelSpecV3));
        s.model_id            = in.modelId;
        s.path_utf8           = pathStorage[i].c_str();
        s.buildconfig_utf8    = configStorage[i].empty() ? nullptr : configStorage[i].c_str();
        s.xpos                = in.xpos;
        s.ypos                = in.ypos;
        s.zpos                = in.zpos;
        s.roll                = in.rollRad;
        s.pitch               = in.pitchRad;
        s.yaw                 = in.yawRad;
        s.scale               = in.scale;
        s.flags               = (placementMode == MARC_PLACEMENT_GUI_EXPLICIT_XYZ)
                                    ? (MARC_MODEL_FLAG_EXPLICIT_XYZ | MARC_MODEL_FLAG_OVERRIDE_ANCHORS)
                                    : MARC_MODEL_FLAG_NONE;
        if (in.generateSupports) {
            s.flags |= MARC_MODEL_FLAG_GENERATE_SUPPORT;
        }
        if (in.hasPerPartConfig) {
            s.flags |= MARC_MODEL_FLAG_HAS_PER_PART_CONFIG;
        }
        s.input_format        = in.inputFormat;
        s.pov_axis_mode       = in.povAxisMode;
        s.unit_scale_override = in.unitScaleOverride;
    }
}

} // namespace Io
} // namespace Core
} // namespace MarcSLM
