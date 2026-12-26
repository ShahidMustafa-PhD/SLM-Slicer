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
    std::uint32_t abiVersion = 0u;
    bool hasSingleModelPreview = false;     // Optional: generate_supports_for_model
    bool hasOutputDirectory = false;        // Optional: set_output_directory
    bool hasCancellation = false;           // Optional: cancel_current_operation
    bool hasProgressCallback = false;       // Optional: register_progress_callback
    bool hasLastErrorMessage = false;       // Optional: get_last_error_message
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
    QString originalStem;
    QString effectiveStlPath;
    QString buildConfigPath;
    QString stylesConfigPath;
    Scene::Aabb3 expectedWorldBounds{};
    Scene::ExplicitPlacementParams explicitPlacement{}; // V2 rotated-AABB world coords
    bool generateSupports = true;
    bool hasPerPartConfig = false;                      // Sets MARC_MODEL_FLAG_HAS_PER_PART_CONFIG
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
 * @brief Thread-safe, strict ABI v2.0 dynamic service wrapping libmarcapi.dll.
 *
 * Guarantees:
 * - Strictly requires V2 exports (get_api_version >= 2.0, set_placement_mode, set_models_v2,
 *   generate_supports_preview, get_support_results, free_support_results); never falls back to V1.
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
     * @brief Cooperative thread-safe cancellation of any currently running DLL job.
     */
    void cancelActiveOperation();
    bool isCancelRequested() const noexcept { return m_cancelRequested.load(); }

private:
    QString queryDllLastError() const;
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

    std::mutex m_execMutex;
    mutable std::mutex m_handleMutex;
    MarcHandle m_activeHandle = nullptr;
    std::atomic<bool> m_cancelRequested{false};
};

} // namespace Infrastructure
} // namespace MarcSLM

#endif // MARCSLM_INFRASTRUCTURE_MARCAPISERVICE_HPP
