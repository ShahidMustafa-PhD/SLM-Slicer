#ifndef MARCSLM_INFRASTRUCTURE_MARCAPISERVICE_HPP
#define MARCSLM_INFRASTRUCTURE_MARCAPISERVICE_HPP

#include "../core/config/BuildConfigSummary.hpp"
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
    std::uint32_t abiVersion = 0x00010000u; // 1.0 when get_api_version() is absent
    bool hasV2Models = false;               // set_models_v2
    bool hasExplicitPlacement = false;      // set_placement_mode
    bool hasOutputDirectory = false;        // set_output_directory
    bool hasSupportPreview = false;         // generate_supports_preview + get/free_support_results
    bool hasSingleModelPreview = false;     // generate_supports_for_model
    bool hasCancellation = false;           // cancel_current_operation
    bool hasProgressCallback = false;       // register_progress_callback
    bool hasLastErrorMessage = false;       // get_last_error_message
    QString dllPath;
    QString loadError;
};

/**
 * @brief Self-contained per-model value snapshot passed from GUI thread to worker thread.
 */
struct MarcJobModelSpec {
    std::int32_t partId = 0;
    std::uint64_t transformEpoch = 0;
    QString partName;
    QString originalStem;     // Original STL base name without extension
    QString effectiveStlPath; // Native path (staged if needed for V1 <=99-byte limit or scale)
    QString buildConfigPath;
    QString stylesConfigPath;
    Scene::Aabb3 expectedWorldBounds{};
    Scene::ExplicitPlacementParams explicitPlacement{}; // V2 rotated-AABB world coords
    Scene::DllTransformParams v1OriginPlacement{};      // V1 raw-origin transform coords
    bool generateSupports = true;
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

    // Fallback policy when running against an older V1 DLL lacking generate_supports_preview:
    // - Always attempts fast discovery of existing OutPut/<stem>_Supports_<type>.stl
    // - If `allowV1FullSliceFallback` is true and no existing support STL is found, executes
    //   the V1 pipeline to export fresh support meshes on explicit user request.
    bool allowV1FullSliceFallback = false;
};

struct MarcSupportMeshOutput {
    std::int32_t partId = 0;
    std::uint64_t transformEpoch = 0;
    bool succeeded = false;
    bool fromV1Fallback = false;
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
    bool usedV1Fallback = false;
    QString errorMessage;
    QStringList logs;
    std::vector<MarcSupportMeshOutput> supportOutputs;
};

/**
 * @brief Thread-safe, dynamic-loading service wrapping libmarcapi.dll (C-ABI v1 & v2).
 *
 * Guarantees:
 * - Zero link-time dependency on V2 exports (safe against older libmarcapi.dll binaries).
 * - Suppresses blocking Win32 DLL MessageBoxes via set_ui_alerts_enabled(0).
 * - Frees all DLL-allocated arrays strictly through matching DLL free_* exports.
 * - Constructs pure VTK data objects (vtkPolyData) on worker thread without touching OpenGL/UI.
 */
class MarcApiService {
public:
    using ProgressSink = std::function<void(const QString& message, int percent)>;
    using LogSink = std::function<void(const QString& line)>;

    MarcApiService();
    ~MarcApiService() = default;

    MarcApiService(const MarcApiService&) = delete;
    MarcApiService& operator=(const MarcApiService&) = delete;

    MarcApiCapabilities ensureLoaded();
    MarcApiCapabilities capabilities() const;

    MarcJobOutcome runSliceJob(const MarcJobRequest& request,
                               const ProgressSink& onProgress = {},
                               const LogSink& onLog = {});

    MarcJobOutcome runSupportPreviewJob(const MarcJobRequest& request,
                                        const ProgressSink& onProgress = {},
                                        const LogSink& onLog = {});

    /**
     * @brief Loads an existing support STL file from disk into a vtkPolyData (worker-safe).
     */
    static bool loadSupportPolyDataFromStl(const QString& stlPath,
                                           vtkSmartPointer<vtkPolyData>& outMesh,
                                           Scene::Aabb3& outBounds,
                                           QString& outError);

    /**
     * @brief Searches candidate OutPut directories for `<stem>_Supports_<type>.stl`
     *        or `<stem>_Supports.stl`.
     */
    static QString discoverExportedSupportStl(const MarcJobModelSpec& model,
                                              const QString& supportType,
                                              const QString& preferredOutputDir,
                                              QString* outElevatedPartStl = nullptr);

    /**
     * @brief Cooperative thread-safe cancellation of any currently running DLL job.
     */
    void cancelActiveOperation();
    bool isCancelRequested() const noexcept { return m_cancelRequested.load(); }

private:
    QString queryDllLastError() const;
    static vtkSmartPointer<vtkPolyData> buildPolyDataFromBuffers(const float* vertices,
                                                                 std::uint32_t vertexCount,
                                                                 const std::uint32_t* indices,
                                                                 std::uint32_t triangleCount,
                                                                 Scene::Aabb3& outBounds);

    mutable std::mutex m_loadMutex;
    MarcApiCapabilities m_caps{};

    std::mutex m_execMutex;
    mutable std::mutex m_handleMutex;
    MarcHandle m_activeHandle = nullptr;
    std::atomic<bool> m_cancelRequested{false};
};

} // namespace Infrastructure
} // namespace MarcSLM

#endif // MARCSLM_INFRASTRUCTURE_MARCAPISERVICE_HPP
