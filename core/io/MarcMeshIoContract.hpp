#ifndef MARCSLM_CORE_IO_MARCMESHIOCONTRACT_HPP
#define MARCSLM_CORE_IO_MARCMESHIOCONTRACT_HPP

#include "../../marc_qtsrc/MarcAPIInterface.h"

#include <cstdint>
#include <string>
#include <vector>

namespace MarcSLM {
namespace Core {
namespace Io {

constexpr std::uint32_t kMarcAbiV2_0 = ((2u << 16) | 0u);
constexpr std::uint32_t kMarcAbiV2_2 = ((2u << 16) | 2u);

inline constexpr bool isAbiAtLeast(std::uint32_t abiVersion,
                                   std::uint16_t requiredMajor,
                                   std::uint16_t requiredMinor) noexcept {
    const std::uint32_t req = (static_cast<std::uint32_t>(requiredMajor) << 16) |
                              static_cast<std::uint32_t>(requiredMinor);
    return abiVersion >= req;
}

struct MeshFormatDescriptor {
    MarcMeshFormat format = MARC_MESH_FORMAT_AUTO;
    std::uint32_t capabilities = 0u;
    std::string name;
    std::string primaryExtension;
    std::vector<std::string> extensions;
    std::string dialogFilter;
};

/**
 * @brief Returns the canonical 5-format static fallback catalog matching ABI v2.2.
 */
std::vector<MeshFormatDescriptor> defaultMeshFormatDescriptors();
std::string defaultCombinedOpenFilter();
std::string stlOnlyOpenFilter();

/**
 * @brief Splits semicolon-separated extensions (e.g. "amf;amf.xml") into lowercase tokens without leading dots.
 */
std::vector<std::string> parseExtensionsCsv(const char* csv);

/**
 * @brief Infers canonical mesh format purely from filename suffix (.stl, .obj, .amf, .amf.xml, .3mf, .pov, .inc).
 */
MarcMeshFormat inferFormatFromPath(const std::string& filePath);

/**
 * @brief Returns true when `filePath` carries a recognized mesh extension that conflicts with `detectedFormat`
 *        (for example, a Wavefront OBJ file mistakenly named `part.stl`).
 */
bool isFormatExtensionMismatched(const std::string& filePath, MarcMeshFormat detectedFormat);

const char* formatShortName(MarcMeshFormat format) noexcept;
const char* formatDisplayName(MarcMeshFormat format) noexcept;
const char* formatPrimaryExtension(MarcMeshFormat format) noexcept;
const char* povAxisModeLabel(MarcPovAxisMode mode) noexcept;
const char* ioStageLabel(MarcIOStage stage) noexcept;
const char* diagnosticCodeName(MarcIODiagnosticCode code) noexcept;

std::string describeDiagnostic(MarcIODiagnosticCode code, const char* dllMessage);
std::string describeErrorCode(MarcErrorCode code, const char* dllLastError);

/**
 * @brief Self-contained input record for building a `MarcModelSpecV3` batch.
 */
struct ModelSpecV3Input {
    std::int32_t modelId = 0;
    std::string pathUtf8;
    std::string buildConfigUtf8;
    double xpos = 0.0;
    double ypos = 0.0;
    double zpos = 0.0;
    double rollRad = 0.0;
    double pitchRad = 0.0;
    double yawRad = 0.0;
    double scale = 1.0;
    bool generateSupports = true;
    bool hasPerPartConfig = false;
    MarcMeshFormat inputFormat = MARC_MESH_FORMAT_AUTO;
    MarcPovAxisMode povAxisMode = MARC_POV_AXIS_PRESERVE_XYZ;
    double unitScaleOverride = 0.0;
};

/**
 * @brief Pin-in-place RAII batch builder holding backing UTF-8 strings alive alongside `MarcModelSpecV3`.
 *
 * Non-copyable and non-movable so even short-string-optimized (SSO) `std::string` buffers
 * never relocate in memory between `populate()` and `set_models_v3()` return.
 */
class ModelSpecV3Batch {
public:
    ModelSpecV3Batch() = default;
    ~ModelSpecV3Batch() = default;

    ModelSpecV3Batch(const ModelSpecV3Batch&) = delete;
    ModelSpecV3Batch& operator=(const ModelSpecV3Batch&) = delete;
    ModelSpecV3Batch(ModelSpecV3Batch&&) = delete;
    ModelSpecV3Batch& operator=(ModelSpecV3Batch&&) = delete;

    void populate(const std::vector<ModelSpecV3Input>& inputs, MarcPlacementMode placementMode);

    MarcModelSpecArrayV3 asArray() const noexcept {
        return MarcModelSpecArrayV3{specs.empty() ? nullptr : specs.data(), specs.size()};
    }

    std::vector<std::string> pathStorage;
    std::vector<std::string> configStorage;
    std::vector<MarcModelSpecV3> specs;
};

} // namespace Io
} // namespace Core
} // namespace MarcSLM

#endif // MARCSLM_CORE_IO_MARCMESHIOCONTRACT_HPP
