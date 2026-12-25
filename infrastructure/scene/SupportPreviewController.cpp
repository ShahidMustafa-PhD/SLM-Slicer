#include "SupportPreviewController.hpp"
#include "../config/JsoncConfigReader.hpp"

#include <QDir>
#include <QFileInfo>
#include <QMetaObject>

#include <cmath>

namespace MarcSLM {
namespace Infrastructure {

SupportPreviewController::SupportPreviewController(Scene::BuildPlateScene* scene,
                                                   MarcApiService* apiService,
                                                   QObject* parent)
    : QObject(parent)
    , m_scene(scene)
    , m_apiService(apiService)
{
    m_debounceTimer.setSingleShot(true);
    m_debounceTimer.setInterval(450);
    connect(&m_debounceTimer, &QTimer::timeout, this, [this]() {
        if (!m_autoUpdateEnabled || !m_scene || m_scene->visiblePartCount() == 0) {
            return;
        }
        const int target = m_pendingAutoTargetPartId;
        m_pendingAutoTargetPartId = -1;
        requestSupportPreview(target, false);
    });

    if (m_scene) {
        connect(m_scene, &Scene::BuildPlateScene::partTransformChanged,
                this, &SupportPreviewController::onPartTransformMutated);
        connect(m_scene, &Scene::BuildPlateScene::partRemoved, this, [this](int) {
            ++m_generation;
            if (m_scene && m_scene->isEmpty() && m_workerThread && m_apiService) {
                m_apiService->cancelActiveOperation();
            }
        });
        connect(m_scene, &Scene::BuildPlateScene::sceneCleared, this, [this]() {
            m_debounceTimer.stop();
            m_hasQueuedRerun = false;
            ++m_generation;
            if (m_workerThread && m_apiService) {
                m_apiService->cancelActiveOperation();
            }
        });
    }
}

SupportPreviewController::~SupportPreviewController() {
    cancelAndWait();
}

void SupportPreviewController::cancelAndWait() {
    m_debounceTimer.stop();
    m_hasQueuedRerun = false;
    ++m_generation;
    if (m_apiService) {
        m_apiService->cancelActiveOperation();
    }
    if (QThread* thread = m_workerThread.data()) {
        // Disconnect finished() BEFORE waiting so queued deleteLater() cannot double-free `thread`.
        QObject::disconnect(thread, nullptr, this, nullptr);
        m_workerThread.clear();
        if (thread->isRunning()) {
            thread->requestInterruption();
            thread->wait();
        }
        delete thread;
        emit busyChanged(false);
    }
}

void SupportPreviewController::setConfiguration(const QString& buildConfigPath,
                                                const QString& stylesConfigPath,
                                                const Config::BuildConfigSummary& summary) {
    m_buildConfigPath = buildConfigPath;
    m_stylesConfigPath = stylesConfigPath.isEmpty() ? buildConfigPath : stylesConfigPath;
    m_configSummary = summary;
    ++m_generation;

    // Existing supports were generated under previous config -> mark stale
    if (m_scene) {
        for (const Scene::ScenePart* p : m_scene->allPartsOrdered()) {
            if (p && p->support.mesh != nullptr && p->support.state == Scene::PartSupportState::Fresh) {
                // Re-trigger via auto-update if active
                if (m_autoUpdateEnabled) {
                    m_pendingAutoTargetPartId = -1;
                    m_debounceTimer.start();
                }
            }
        }
    }
}

void SupportPreviewController::setAutoUpdateEnabled(bool enabled) {
    if (m_autoUpdateEnabled == enabled) {
        return;
    }
    m_autoUpdateEnabled = enabled;
    if (!m_autoUpdateEnabled) {
        m_debounceTimer.stop();
    } else if (m_scene && m_scene->visiblePartCount() > 0 && hasConfiguration()) {
        m_pendingAutoTargetPartId = -1;
        m_debounceTimer.start();
    }
}

void SupportPreviewController::onPartTransformMutated(int partId) {
    // Bump generation and cancel any stale in-flight computation immediately
    ++m_generation;
    if (m_workerThread && m_apiService) {
        m_apiService->cancelActiveOperation();
    }

    if (!m_autoUpdateEnabled || !hasConfiguration()) {
        return;
    }

    // Only auto-trigger rapid background DLL generation when V2 support preview is available;
    // on older V1 DLLs, avoid auto-launching full layer-slicing exports during interactive gizmo moves.
    if (m_apiService) {
        const MarcApiCapabilities caps = m_apiService->ensureLoaded();
        if (!caps.hasSupportPreview) {
            return;
        }
    }

    if (m_pendingAutoTargetPartId == -1 || m_pendingAutoTargetPartId == partId) {
        m_pendingAutoTargetPartId = partId;
    } else {
        m_pendingAutoTargetPartId = -1; // Multiple parts changed -> regenerate all visible
    }
    m_debounceTimer.start();
}

bool SupportPreviewController::ensurePreviewStagingDir(QString& outError) {
    if (!m_previewDir) {
        m_previewDir = std::make_unique<QTemporaryDir>(
            QDir::tempPath() + QStringLiteral("/mslm-sup-XXXXXX"));
    }
    if (!m_previewDir->isValid()) {
        outError = QStringLiteral("Failed to create temporary directory for support preview.");
        m_previewDir.reset();
        return false;
    }
    return true;
}

void SupportPreviewController::requestSupportPreview(int targetPartId, bool explicitUserAction) {
    if (!m_scene || !m_apiService) {
        return;
    }
    if (m_scene->visiblePartCount() == 0) {
        if (explicitUserAction) {
            emit logMessage(tr("-No visible models on the build plate for support generation."));
        }
        return;
    }

    // If a job is currently running, signal cancellation and queue one coalesced rerun
    if (m_workerThread) {
        m_hasQueuedRerun = true;
        m_queuedTargetPartId = targetPartId;
        m_queuedExplicitAction = m_queuedExplicitAction || explicitUserAction;
        m_apiService->cancelActiveOperation();
        return;
    }

    const MarcApiCapabilities caps = m_apiService->ensureLoaded();
    if (!caps.dllLoaded && explicitUserAction) {
        emit logMessage(QString("-%1").arg(caps.loadError));
        emit previewFinished(false, caps.loadError);
        return;
    }

    if (m_buildConfigPath.isEmpty() || !QFileInfo::exists(m_buildConfigPath)) {
        if (explicitUserAction) {
            // Even without config loaded, check if pre-exported OutPut/<stem>_Supports_*.stl exists on disk!
            QString stagingErr;
            if (ensurePreviewStagingDir(stagingErr)) {
                QString snapErr;
                MarcJobRequest diskReq;
                diskReq.models = m_scene->createMarcJobSnapshot(
                    QString(), QString(), m_previewDir->path(), false, snapErr);
                diskReq.targetPartId = targetPartId;
                diskReq.allowV1FullSliceFallback = false;
                if (!diskReq.models.empty()) {
                    bool anyExisting = false;
                    for (const auto& m : diskReq.models) {
                        if (!MarcApiService::discoverExportedSupportStl(m, QStringLiteral("tree"), QString()).isEmpty()) {
                            anyExisting = true;
                            break;
                        }
                    }
                    if (anyExisting) {
                        emit logMessage(tr("-No config JSON loaded; loading discovered support STL(s) from OutPut/..."));
                        const std::uint64_t gen = ++m_generation;
                        launchWorkerJob(std::move(diskReq), gen);
                        return;
                    }
                }
            }
            const QString msg = tr("Please select a build configuration JSON file ('Add Config') before generating supports, or use right-click -> 'Load Support STL...' on a part.");
            emit logMessage(QString("-%1").arg(msg));
            emit previewFinished(false, msg);
        }
        return;
    }

    QString dirErr;
    if (!ensurePreviewStagingDir(dirErr)) {
        emit logMessage(QString("-%1").arg(dirErr));
        emit previewFinished(false, dirErr);
        return;
    }

    // Prepare comment-stripped preview config ensuring 3D support mesh export is enabled
    const QString previewCfgPath = QDir(m_previewDir->path()).filePath(QStringLiteral("preview_cfg.json"));
    QString cfgErr;
    const QString effectiveCfgPath =
        JsoncConfigReader::writePreviewConfigOverride(m_buildConfigPath, previewCfgPath, cfgErr)
            ? previewCfgPath
            : m_buildConfigPath;

    const bool requireShortV1Paths = !caps.hasV2Models;
    QString snapErr;
    std::vector<MarcJobModelSpec> models = m_scene->createMarcJobSnapshot(
        effectiveCfgPath,
        effectiveCfgPath,
        m_previewDir->path(),
        requireShortV1Paths,
        snapErr);

    if (models.empty()) {
        const QString err = snapErr.isEmpty() ? tr("No visible models available.") : snapErr;
        emit logMessage(QString("-%1").arg(err));
        emit previewFinished(false, err);
        return;
    }

    if (targetPartId > 0) {
        m_scene->setPartSupportGenerating(targetPartId);
    } else {
        m_scene->setAllVisibleSupportsGenerating();
    }

    MarcJobRequest req;
    req.bedWidthMm = static_cast<float>(m_scene->plateRadius() * 2.0);
    req.bedDepthMm = static_cast<float>(m_scene->plateRadius() * 2.0);
    req.spacingMm = static_cast<float>(m_configSummary.duplicateDistanceMm);
    req.placementMode = m_placementMode;
    req.configJsonPath = effectiveCfgPath;
    req.stylesJsonPath = effectiveCfgPath;
    req.outputDirectory = QDir(m_previewDir->path()).filePath(QStringLiteral("OutPut"));
    QDir().mkpath(req.outputDirectory);
    req.configSummary = m_configSummary;
    req.models = std::move(models);
    req.targetPartId = targetPartId;
    req.allowV1FullSliceFallback = explicitUserAction && !caps.hasSupportPreview;

    const std::uint64_t gen = ++m_generation;
    launchWorkerJob(std::move(req), gen);
}

void SupportPreviewController::launchWorkerJob(MarcJobRequest request, std::uint64_t generation) {
    emit busyChanged(true);
    emit progressChanged(tr("Generating 3D support preview..."), -1);

    const std::vector<MarcJobModelSpec> requestModelsCopy = request.models;
    MarcApiService* api = m_apiService;
    QPointer<SupportPreviewController> self(this);

    QThread* thread = QThread::create([self, api, req = std::move(request), requestModelsCopy, generation]() {
        auto onProg = [self, generation](const QString& msg, int pct) {
            if (!self || self->m_generation.load() != generation) {
                return;
            }
            QMetaObject::invokeMethod(self.data(), [self, msg, pct]() {
                if (self) {
                    emit self->progressChanged(msg, pct);
                }
            }, Qt::QueuedConnection);
        };

        auto onLog = [self](const QString& line) {
            if (!self) {
                return;
            }
            QMetaObject::invokeMethod(self.data(), [self, line]() {
                if (self) {
                    emit self->logMessage(line);
                }
            }, Qt::QueuedConnection);
        };

        MarcJobOutcome outcome = api->runSupportPreviewJob(req, onProg, onLog);

        if (!self) {
            return;
        }
        QMetaObject::invokeMethod(self.data(), [self, outcome = std::move(outcome), requestModelsCopy, generation]() {
            if (!self) {
                return;
            }
            if (outcome.cancelled || self->m_generation.load() != generation) {
                emit self->logMessage(tr("-Discarded superseded support preview job."));
                return;
            }

            if (!outcome.succeeded && outcome.supportOutputs.empty()) {
                for (const auto& m : requestModelsCopy) {
                    if (self->m_scene) {
                        self->m_scene->setPartSupportError(m.partId, outcome.errorMessage);
                    }
                }
                emit self->logMessage(QString("-Support preview failed: %1").arg(outcome.errorMessage));
                emit self->previewFinished(false, outcome.errorMessage);
                return;
            }

            const int applied = self->applySupportOutputs(outcome.supportOutputs, requestModelsCopy);
            const QString summary = tr("Support preview ready (%1 part%2 updated).")
                                        .arg(applied)
                                        .arg(applied == 1 ? "" : "s");
            emit self->previewFinished(applied > 0, summary);
        }, Qt::QueuedConnection);
    });

    m_workerThread = thread;
    connect(thread, &QThread::finished, this, [this, thread]() {
        if (m_workerThread == thread) {
            m_workerThread.clear();
        }
        thread->deleteLater();
        emit busyChanged(!m_workerThread.isNull());

        if (m_hasQueuedRerun) {
            const int nextTarget = m_queuedTargetPartId;
            const bool nextExplicit = m_queuedExplicitAction;
            m_hasQueuedRerun = false;
            m_queuedTargetPartId = -1;
            m_queuedExplicitAction = false;
            requestSupportPreview(nextTarget, nextExplicit);
        }
    });

    thread->start();
}

void SupportPreviewController::loadSupportStlForPart(int partId, const QString& stlFilePath) {
    if (!m_scene || stlFilePath.isEmpty()) {
        return;
    }
    const Scene::ScenePart* p = m_scene->part(partId);
    if (!p) {
        return;
    }

    if (m_workerThread) {
        emit logMessage(tr("-Wait for the active background support job to complete first."));
        return;
    }

    const std::uint64_t expectedEpoch = p->transformEpoch;
    const QString partName = p->name;
    m_scene->setPartSupportGenerating(partId);
    emit busyChanged(true);
    emit progressChanged(tr("Loading support STL '%1'...").arg(QFileInfo(stlFilePath).fileName()), -1);

    QPointer<SupportPreviewController> self(this);
    QThread* thread = QThread::create([self, partId, partName, stlFilePath, expectedEpoch]() {
        vtkSmartPointer<vtkPolyData> mesh;
        Scene::Aabb3 bounds{};
        QString err;
        const bool ok = MarcApiService::loadSupportPolyDataFromStl(stlFilePath, mesh, bounds, err);

        if (!self) {
            return;
        }
        QMetaObject::invokeMethod(self.data(), [self, ok, partId, partName, stlFilePath, expectedEpoch, mesh, bounds, err]() {
            if (!self || !self->m_scene) {
                return;
            }
            const Scene::ScenePart* current = self->m_scene->part(partId);
            if (!current) {
                return;
            }
            if (!ok || !mesh) {
                self->m_scene->setPartSupportError(partId, err);
                emit self->logMessage(QString("-Failed to load support STL: %1").arg(err));
                emit self->previewFinished(false, err);
                return;
            }

            self->m_scene->attachManualSupportMesh(partId, mesh, bounds, stlFilePath, MARC_COORD_BUILD_PLATE_WORLD);
            if (current->transformEpoch != expectedEpoch) {
                self->m_scene->setPartTransform(partId, current->transform);
            }

            emit self->logMessage(tr("-Attached support STL '%1' to '%2' (%3 triangles, Z=[%4, %5] mm).")
                                      .arg(QFileInfo(stlFilePath).fileName())
                                      .arg(partName)
                                      .arg(mesh->GetNumberOfPolys())
                                      .arg(bounds.minZ, 0, 'f', 2)
                                      .arg(bounds.maxZ, 0, 'f', 2));
            emit self->previewFinished(true, tr("Loaded support mesh for '%1'.").arg(partName));
        }, Qt::QueuedConnection);
    });

    m_workerThread = thread;
    connect(thread, &QThread::finished, this, [this, thread]() {
        if (m_workerThread == thread) {
            m_workerThread.clear();
        }
        thread->deleteLater();
        emit busyChanged(false);
    });
    thread->start();
}

int SupportPreviewController::applySupportOutputs(
    const std::vector<MarcSupportMeshOutput>& outputs,
    const std::vector<MarcJobModelSpec>& requestModels) {
    if (!m_scene) {
        return 0;
    }

    int appliedCount = 0;
    for (const MarcSupportMeshOutput& out : outputs) {
        if (!m_scene->applyPartSupportOutput(out)) {
            continue;
        }
        ++appliedCount;

        const Scene::ScenePart* p = m_scene->part(out.partId);
        if (!p) {
            continue;
        }

        // Quantitative alignment audit: check support base on Z=0 and optional elevated-part parity
        const double baseZError = std::abs(out.supportBounds.minZ);
        QString alignReport = QString("Z_base=%1 mm").arg(out.supportBounds.minZ, 0, 'f', 3);

        if (out.hasElevatedPartBounds) {
            for (const auto& m : requestModels) {
                if (m.partId == out.partId) {
                    const Scene::Vec3 guiCenter = m.expectedWorldBounds.center();
                    const Scene::Vec3 dllCenter = out.elevatedPartBounds.center();
                    const double dx = std::abs(guiCenter[0] - dllCenter[0]);
                    const double dy = std::abs(guiCenter[1] - dllCenter[1]);
                    const double dz = std::abs(m.expectedWorldBounds.minZ - out.elevatedPartBounds.minZ);
                    alignReport += QString(", dXY=(%1, %2) mm, dZ_min=%3 mm")
                                       .arg(dx, 0, 'f', 3)
                                       .arg(dy, 0, 'f', 3)
                                       .arg(dz, 0, 'f', 3);
                    if ((dx > 0.05 || dy > 0.05 || dz > 0.05) && out.fromV1Fallback) {
                        emit logMessage(tr("-Note: Older V1 DLL exported supports at auto-centered coordinates "
                                           "(dXY=%1/%2 mm, dZ=%3 mm). Rebuilding D:\\Slicer-Library with V2 "
                                           "MARC_PLACEMENT_GUI_EXPLICIT_XYZ will lock dXYZ < 0.05 mm.")
                                            .arg(dx, 0, 'f', 2)
                                            .arg(dy, 0, 'f', 2)
                                            .arg(dz, 0, 'f', 2));
                    }
                    break;
                }
            }
        } else if (baseZError > 0.05) {
            alignReport += QString(" [base > 0.05 mm off Z=0]");
        }

        emit logMessage(tr("-Supports loaded for '%1': %2 tris (%3)")
                            .arg(p->name)
                            .arg(out.triangleCount)
                            .arg(alignReport));
    }

    return appliedCount;
}

} // namespace Infrastructure
} // namespace MarcSLM
