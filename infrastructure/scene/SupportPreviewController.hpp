#ifndef MARCSLM_INFRASTRUCTURE_SCENE_SUPPORTPREVIEWCONTROLLER_HPP
#define MARCSLM_INFRASTRUCTURE_SCENE_SUPPORTPREVIEWCONTROLLER_HPP

#include "BuildPlateScene.hpp"
#include "../MarcApiService.hpp"
#include "../../core/config/BuildConfigSummary.hpp"

#include <QObject>
#include <QPointer>
#include <QString>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>

#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

namespace MarcSLM {
namespace Infrastructure {

/**
 * @brief Coordinates non-blocking background 3D support generation, debounced
 *        auto-updates, epoch-checked result application, and V1/manual STL fallbacks.
 */
class SupportPreviewController : public QObject {
    Q_OBJECT

public:
    explicit SupportPreviewController(Scene::BuildPlateScene* scene,
                                      MarcApiService* apiService,
                                      QObject* parent = nullptr);
    ~SupportPreviewController() override;

    SupportPreviewController(const SupportPreviewController&) = delete;
    SupportPreviewController& operator=(const SupportPreviewController&) = delete;

    void setConfiguration(const QString& buildConfigPath,
                          const QString& stylesConfigPath,
                          const Config::BuildConfigSummary& summary);

    bool hasConfiguration() const noexcept { return !m_buildConfigPath.isEmpty(); }
    const Config::BuildConfigSummary& configSummary() const noexcept { return m_configSummary; }

    void setPlacementMode(MarcPlacementMode mode) noexcept { m_placementMode = mode; }
    MarcPlacementMode placementMode() const noexcept { return m_placementMode; }

    void setAutoUpdateEnabled(bool enabled);
    bool isAutoUpdateEnabled() const noexcept { return m_autoUpdateEnabled; }

    bool isBusy() const noexcept { return !m_workerThread.isNull(); }

    /**
     * @brief Requests asynchronous support generation for one part (`targetPartId > 0`)
     *        or all visible parts (`targetPartId <= 0`).
     * @param explicitUserAction True when user clicked "Generate Supports"; allows V1 DLL
     *        fallback export if V2 `generate_supports_preview` is not yet present.
     */
    void requestSupportPreview(int targetPartId = -1, bool explicitUserAction = true);

    /**
     * @brief Loads an existing support STL directly from disk onto `partId` on a worker thread.
     */
    void loadSupportStlForPart(int partId, const QString& stlFilePath);

    /**
     * @brief Applies harvested support meshes (from either preview or full slice) on GUI thread
     *        and logs quantitative build-plate alignment verification metrics.
     */
    int applySupportOutputs(const std::vector<MarcSupportMeshOutput>& outputs,
                            const std::vector<MarcJobModelSpec>& requestModels);

    /**
     * @brief Cancels any active background preview job and waits cleanly for thread exit.
     */
    void cancelAndWait();
    void requestCancel();

signals:
    void busyChanged(bool busy);
    void progressChanged(const QString& message, int percent);
    void logMessage(const QString& message);
    void previewFinished(bool succeeded, const QString& summaryMessage);

private:
    bool ensurePreviewStagingDir(QString& outError);
    void onPartTransformMutated(int partId);
    void launchWorkerJob(MarcJobRequest request, std::uint64_t generation);

    Scene::BuildPlateScene* m_scene = nullptr;
    MarcApiService* m_apiService = nullptr;

    QString m_buildConfigPath;
    QString m_stylesConfigPath;
    Config::BuildConfigSummary m_configSummary{};
    MarcPlacementMode m_placementMode = MARC_PLACEMENT_GUI_EXPLICIT_XYZ;
    bool m_autoUpdateEnabled = false;

    QTimer m_debounceTimer;
    int m_pendingAutoTargetPartId = -1;

    std::unique_ptr<QTemporaryDir> m_previewDir;
    QPointer<QThread> m_workerThread;
    std::atomic<std::uint64_t> m_generation{1};

    bool m_hasQueuedRerun = false;
    int m_queuedTargetPartId = -1;
    bool m_queuedExplicitAction = false;
};

} // namespace Infrastructure
} // namespace MarcSLM

#endif // MARCSLM_INFRASTRUCTURE_SCENE_SUPPORTPREVIEWCONTROLLER_HPP
