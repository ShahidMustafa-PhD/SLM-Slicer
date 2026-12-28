#ifndef MARCSLM_INFRASTRUCTURE_MARCAPISERVICE_HPP
#define MARCSLM_INFRASTRUCTURE_MARCAPISERVICE_HPP

#include "../core/config/BuildConfigSummary.hpp"
#include "../core/io/MarcMeshIoContract.hpp"
#include "../core/scene/PartTransform.hpp"
#include "../marc_qtsrc/MarcAPIInterface.h"

#include <QString>
#include <QStringList>

#include <vtkPolyData.h>
#include <vtkSmartPointer.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <vector>

namespace MarcSLM {
namespace Infrastructure {

struct MarcApiCapabilities {
    bool dllLoaded = false;
    std::uint32_t abiVersion = 0u;
    bool hasSingleModelPreview = false;     // Optional: generate_supports_for_model
    bool hasOutputDirectory = false;        // Optional: set_output_directory
    bool hasCancellation = false;           // Optional: cancel_current_operation
    bool hasProgressCallback = false;       // Optional: register_progress_callback
    bool hasLastErrorMessage = false;       // Optional: get_last_error_message

    // ABI v2.2 multi-format & interconversion capabilities
    bool hasV2_2Api = false;                // Full ABI v2.2 suite available
    bool hasSetModelsV3 = false;            // set_models_v3
    bool hasFormatCatalog = false;          // get_supported_mesh_formats + free_mesh_format_info_array
    bool hasDetectMeshFormat = false;       // detect_mesh_format
    bool hasConvertMeshFile = false;        // convert_mesh_file + free_convert_result
    bool hasExportLoadedModel = false;      // export_loaded_model + free_convert_result + set_models_v3
    bool hasStructuredIoCallbacks = false;  // register_io_progress_callback + register_io_diagnostic_callback

    QString dllPath;
    QString loadError;
};

struct MeshFormatInfoDto {
    MarcMeshFormat format = MARC_MESH_FORMAT_AUTO;
    std::uint32_t capabilities = 0u;
    QString name;
    QString primaryExtension;
    QStringList extensions;
    QString dialogFilter;
};

struct MeshFormatCatalog {
    bool fromDll = false;
    std::vector<MeshFormatInfoDto> formats;
    QString combinedOpenFilter;

    QString openDialogFilter(bool v22MultiFormatEnabled) const;
    QStringList acceptedExtensions(bool v22MultiFormatEnabled) const;
    const MeshFormatInfoDto* findFormat(MarcMeshFormat fmt) const;
    bool hasCapability(MarcMeshFormat fmt, MarcMeshFormatCaps cap) const;
};

struct IoProgressUpdate {
    MarcIOStage stage = MARC_IO_STAGE_SNIFFING;
    QString stageLabel;
    int percent = 0;
    std::uint64_t itemsProcessed = 0;
    std::uint64_t itemsTotal = 0;
    QString message;
};

struct IoDiagnosticEntry {
    int severity = 0; // 0 = Info, 1 = Warning, 2 = Error
    MarcIODiagnosticCode code = MARC_DIAG_NONE;
    MarcMeshFormat srcFormat = MARC_MESH_FORMAT_AUTO;
    MarcMeshFormat dstFormat = MARC_MESH_FORMAT_AUTO;
    QString codeName;
    QString message;
};

/**
 * @brief Self-contained per-model value snapshot passed from GUI thread to worker thread.
 */
struct MarcJobModelSpec {
    std::int32_t partId = 0;
    std::uint64_t transformEpoch = 0;
    QString partName;
    QString originalStem;
    QString effectiveStlPath;               // Under ABI v2.2: effective source path (.stl/.obj/.amf/.3mf/.pov)
    QString buildConfigPath;
    QString stylesConfigPath;
    Scene::Aabb3 expectedWorldBounds{};
    Scene::ExplicitPlacementParams explicitPlacement{}; // V2 rotated-AABB world coords
    bool generateSupports = true;
    bool hasPerPartConfig = false;          // Sets MARC_MODEL_FLAG_HAS_PER_PART_CONFIG

    // ABI v2.2 format & coordinate ingestion options
    MarcMeshFormat inputFormat = MARC_MESH_FORMAT_AUTO;
    MarcPovAxisMode povAxisMode = MARC_POV_AXIS_PRESERVE_XYZ;
    double unitScaleOverride = 0.0;         // <= 0.0 = auto/file unit; > 0.0 = custom multiplier
};

struct MarcJobRequest {
    float bedWidthMm = 200.0f;
    float bedDepthMm = 200.0f;
    float spacingMm = 5.0f;
    MarcPlacementMode placementMode = MARC_PLACEMENT_GUI_EXPLICIT_XYZ;
    QString configJsonPath;
    QString stylesJsonPath;
    QString outputDirectory;
    Config::BuildConfigSummary configSummary{};
    std::vector<MarcJobModelSpec> models;

    // Optional single-part target (-1 = all models in `models`)
    std::int32_t targetPartId = -1;
};

struct MeshConvertRequest {
    QString inputPath;
    QString outputPath;
    MarcMeshFormat srcFormat = MARC_MESH_FORMAT_AUTO;
    MarcMeshFormat dstFormat = MARC_MESH_FORMAT_AUTO;
    std::uint32_t flags = MARC_CONV_FLAG_CREATE_PARENT_DIRS;
    MarcPovAxisMode povAxisMode = MARC_POV_AXIS_PRESERVE_XYZ;
    double unitScaleOverride = 0.0;
};

struct LoadedModelExportRequest {
    MarcJobModelSpec model;
    float bedWidthMm = 200.0f;
    float bedDepthMm = 200.0f;
    float spacingMm = 5.0f;
    MarcPlacementMode placementMode = MARC_PLACEMENT_GUI_EXPLICIT_XYZ;
    QString globalConfigJsonPath;
    QString outputPath;
    MarcMeshFormat dstFormat = MARC_MESH_FORMAT_STL;
    std::uint32_t flags = MARC_CONV_FLAG_CREATE_PARENT_DIRS | MARC_CONV_FLAG_APPLY_WORLD_TRAFO;
    MarcPovAxisMode povAxisMode = MARC_POV_AXIS_PRESERVE_XYZ;
    double unitScaleOverride = 0.0;
};

struct MeshConvertOutcome {
    bool succeeded = false;
    bool cancelled = false;
    MarcErrorCode status = MARC_E_FAIL;
    MarcMeshFormat resolvedSrcFormat = MARC_MESH_FORMAT_AUTO;
    MarcMeshFormat resolvedDstFormat = MARC_MESH_FORMAT_AUTO;
    double elapsedMs = 0.0;
    std::uint32_t vertexCount = 0;
    std::uint32_t triangleCount = 0;
    std::uint32_t objectCount = 0;
    std::uint64_t outputBytes = 0;
    std::uint32_t warningCount = 0;
    double bboxMin[3] = {0.0, 0.0, 0.0};
    double bboxMax[3] = {0.0, 0.0, 0.0};
    QString inputUnit;
    QString outputUnit;
    QString resolvedOutputPath;
    QString summaryMessage;
    QString errorMessage;
    std::vector<IoDiagnosticEntry> diagnostics;
};

struct MarcSupportMeshOutput {
    std::int32_t partId = 0;
    std::uint64_t transformEpoch = 0;
    bool succeeded = false;
    MarcCoordinateFrame coordinateFrame = MARC_COORD_BUILD_PLATE_WORLD;
    vtkSmartPointer<vtkPolyData> supportMesh;
    Scene::Aabb3 supportBounds{};
    bool hasElevatedPartBounds = false;
    Scene::Aabb3 elevatedPartBounds{};
    QString supportStlPath;
    QString elevatedPartStlPath;
    std::uint64_t triangleCount = 0;
    double overhangAreaMm2 = 0.0;
    double supportVolumeMm3 = 0.0;
    QString errorMessage;
};

struct MarcJobOutcome {
    bool succeeded = false;
    bool cancelled = false;
    QString errorMessage;
    QStringList logs;
    std::vector<MarcSupportMeshOutput> supportOutputs;
};

/**
 * @brief Thread-safe ABI v2.2 (with v2.0 fallback) dynamic service wrapping libmarcapi.dll.
 *
 * Guarantees:
 * - Enforces ABI v2.0+ minimum; upgrades automatically to set_models_v3 and 5-format I/O on v2.2+.
 * - Serializes all DLL calls through a shared execution mutex while isolating per-job MarcHandles.
 * - Suppresses blocking Win32 DLL MessageBoxes via set_ui_alerts_enabled(0).
 * - Frees all DLL-allocated buffers strictly through matching DLL free_* exports.
 * - Constructs pure VTK data objects (vtkPolyData) on worker thread without touching OpenGL/UI.
 */
class MarcApiService {
public:
    using ProgressSink = std::function<void(const QString& message, int percent)>;
    using LogSink = std::function<void(const QString& line)>;
    using IoProgressSink = std::function<void(const IoProgressUpdate& progress)>;
    using IoDiagnosticSink = std::function<void(const IoDiagnosticEntry& diagnostic)>;

    MarcApiService();
    ~MarcApiService() = default;

    MarcApiService(const MarcApiService&) = delete;
    MarcApiService& operator=(const MarcApiService&) = delete;

    MarcApiCapabilities ensureLoaded();
    MarcApiCapabilities capabilities() const;
    MeshFormatCatalog meshFormatCatalog();

    /**
     * @brief Sniffs a file's actual 3D format via magic bytes + extension (v2.2 DLL)
     *        or falls back to extension inference on v2.0-v2.1.
     */
    bool detectMeshFormat(const QString& filePath,
                          MarcMeshFormat& outFormat,
                          QString& outError);

    MarcJobOutcome runSliceJob(const MarcJobRequest& request,
                               const ProgressSink& onProgress = {},
                               const LogSink& onLog = {});

    MarcJobOutcome runSupportPreviewJob(const MarcJobRequest& request,
                                        const ProgressSink& onProgress = {},
                                        const LogSink& onLog = {});

    MeshConvertOutcome runConvertFileJob(const MeshConvertRequest& request,
                                         const IoProgressSink& onProgress = {},
                                         const IoDiagnosticSink& onDiagnostic = {});

    MeshConvertOutcome runExportLoadedModelJob(const LoadedModelExportRequest& request,
                                               const IoProgressSink& onProgress = {},
                                               const IoDiagnosticSink& onDiagnostic = {});

    /**
     * @brief Loads an existing binary/ASCII STL file from disk into a vtkPolyData (worker-safe).
     */
    static bool loadSupportPolyDataFromStl(const QString& stlPath,
                                           vtkSmartPointer<vtkPolyData>& outMesh,
                                           Scene::Aabb3& outBounds,
                                           QString& outError);

    /**
     * @brief Cooperative thread-safe cancellation of any currently running DLL job.
     */
    void cancelActiveOperation();
    bool isCancelRequested() const noexcept { return m_cancelRequested.load(); }

private:
    QString queryDllLastError() const;
    static MeshFormatCatalog buildStaticFallbackCatalog();
    static void collectSupportResults(MarcHandle handle,
                                      const MarcJobRequest& request,
                                      MarcJobOutcome& outcome);
    static vtkSmartPointer<vtkPolyData> buildPolyDataFromBuffers(const float* vertices,
                                                                 std::uint32_t vertexCount,
                                                                 const std::uint32_t* indices,
                                                                 std::uint32_t triangleCount,
                                                                 Scene::Aabb3& outBounds);

    mutable std::mutex m_loadMutex;
    MarcApiCapabilities m_caps{};
    MeshFormatCatalog m_formatCatalog{};
    bool m_catalogInitialized = false;

    std::mutex m_execMutex;
    mutable std::mutex m_handleMutex;
    MarcHandle m_activeHandle = nullptr;
    std::atomic<bool> m_cancelRequested{false};
};

} // namespace Infrastructure
} // namespace MarcSLM

#endif // MARCSLM_INFRASTRUCTURE_MARCAPISERVICE_HPP
