#include "BuildPlateScene.hpp"
#include "../config/JsoncConfigReader.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

#include <vtkMassProperties.h>
#include <vtkPoints.h>
#include <vtkSTLReader.h>
#include <vtkSTLWriter.h>
#include <vtkTriangleFilter.h>

#include <algorithm>
#include <cmath>
#include <limits>

namespace MarcSLM {
namespace Scene {

BuildPlateScene::BuildPlateScene(double plateRadiusMm, double maxBuildHeightMm, QObject* parent)
    : QObject(parent)
    , m_plateRadius(plateRadiusMm)
    , m_maxBuildHeight(maxBuildHeightMm)
{
}

void BuildPlateScene::setBuildVolume(double radiusMm, double heightMm) {
    if (radiusMm <= 1.0 || heightMm <= 1.0) {
        return;
    }
    m_plateRadius = radiusMm;
    m_maxBuildHeight = heightMm;
    recomputeValidation();
    emit buildVolumeChanged(m_plateRadius, m_maxBuildHeight);
}

void BuildPlateScene::setGlobalConfig(const Config::BuildConfig& cfg) {
    if (m_globalConfig.equals(cfg)) {
        return;
    }
    m_globalConfig = cfg;
    refreshAllPartConfigFiles();
    emit globalConfigChanged();
}

QString BuildPlateScene::activeModelDirectory() const {
    for (PartId id : m_partOrder) {
        const ScenePart* p = part(id);
        if (p && !p->sourceFilePath.isEmpty()) {
            const QFileInfo fi(p->sourceFilePath);
            if (fi.dir().exists()) {
                return fi.absolutePath();
            }
        }
    }
    return m_lastModelDirectory;
}

void BuildPlateScene::setLastModelDirectory(const QString& dirPath) {
    if (!dirPath.isEmpty() && QDir(dirPath).exists()) {
        m_lastModelDirectory = QDir(dirPath).absolutePath();
    }
}

QString BuildPlateScene::computePartConfigPath(const ScenePart& partRef) const {
    QString baseDir = QFileInfo(partRef.sourceFilePath).absolutePath();
    if (baseDir.isEmpty() || !QDir(baseDir).exists()) {
        baseDir = activeModelDirectory();
    }
    if (baseDir.isEmpty()) {
        baseDir = QDir::currentPath();
    }

    QString cleanName = partRef.name.trimmed();
    cleanName.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9_\\-]+")), QStringLiteral("_"));
    if (cleanName.isEmpty()) {
        cleanName = QStringLiteral("model");
    }
    return QDir(baseDir).filePath(QString("%1_part%2_config.json").arg(cleanName).arg(partRef.id));
}

int BuildPlateScene::visiblePartCount() const noexcept {
    int count = 0;
    for (PartId id : m_partOrder) {
        auto it = m_parts.find(id);
        if (it != m_parts.end() && it->second && it->second->visible) {
            ++count;
        }
    }
    return count;
}

bool BuildPlateScene::buildSnapshotFromStlFile(const QString& canonicalSourcePath,
                                               const QString& stlPathToRead,
                                               MarcMeshFormat inputFormat,
                                               MarcPovAxisMode povAxisMode,
                                               double unitScaleOverride,
                                               const QString& previewProxyPath,
                                               PartSnapshot& outSnapshot,
                                               QString& outError) {
    const QFileInfo srcInfo(canonicalSourcePath);
    const QFileInfo readInfo(stlPathToRead);
    if (!readInfo.exists() || !readInfo.isFile() || readInfo.size() == 0) {
        outError = QString("File does not exist or is empty: %1").arg(stlPathToRead);
        return false;
    }

    auto reader = vtkSmartPointer<vtkSTLReader>::New();
    reader->SetFileName(readInfo.absoluteFilePath().toUtf8().constData());
    reader->Update();
    vtkPolyData* rawOutput = reader->GetOutput();

    if (!rawOutput || rawOutput->GetNumberOfPoints() == 0 || rawOutput->GetNumberOfCells() == 0) {
        outError = QString("Mesh file contains 0 triangles or could not be parsed: %1").arg(srcInfo.fileName());
        return false;
    }

    auto triFilter = vtkSmartPointer<vtkTriangleFilter>::New();
    triFilter->SetInputData(rawOutput);
    triFilter->Update();

    auto cleanMesh = vtkSmartPointer<vtkPolyData>::New();
    cleanMesh->DeepCopy(triFilter->GetOutput());

    if (cleanMesh->GetNumberOfPolys() == 0) {
        outError = QString("Mesh contains no valid triangular facets: %1").arg(srcInfo.fileName());
        return false;
    }

    double b[6] = {0, 0, 0, 0, 0, 0};
    cleanMesh->GetBounds(b);

    auto massProps = vtkSmartPointer<vtkMassProperties>::New();
    massProps->SetInputData(cleanMesh);
    massProps->Update();
    const double volMm3 = std::abs(massProps->GetVolume());

    QString displayStem = srcInfo.completeBaseName();
    if (displayStem.endsWith(QStringLiteral(".amf"), Qt::CaseInsensitive)) {
        displayStem.chop(4);
    }

    outSnapshot = PartSnapshot{};
    outSnapshot.name = displayStem.isEmpty() ? QStringLiteral("Model") : displayStem;
    outSnapshot.sourceFilePath = srcInfo.exists() ? srcInfo.absoluteFilePath() : canonicalSourcePath;
    outSnapshot.previewProxyStlPath = previewProxyPath;
    outSnapshot.inputFormat = inputFormat;
    outSnapshot.povAxisMode = povAxisMode;
    outSnapshot.unitScaleOverride = unitScaleOverride;
    outSnapshot.mesh = cleanMesh;
    outSnapshot.rawBounds = Aabb3{b[0], b[1], b[2], b[3], b[4], b[5]};
    outSnapshot.triangleCount = static_cast<std::uint64_t>(cleanMesh->GetNumberOfPolys());
    outSnapshot.volumeMm3 = volMm3;
    outSnapshot.visible = true;
    outSnapshot.transform = PartTransform{};
    outSnapshot.transform.zLift = 0.0;
    return true;
}

void BuildPlateScene::assignNonOverlappingSpawn(PartSnapshot& snapshot) {
    const QFileInfo info(snapshot.sourceFilePath);
    if (info.dir().exists()) {
        m_lastModelDirectory = info.absolutePath();
    }
    snapshot.transform.zLift = 0.0;
    snapshot.transform.translation = computeNonOverlappingSpawnTranslation(snapshot.rawBounds, 0.0);
}

bool BuildPlateScene::loadMeshFile(const QString& filePath, PartSnapshot& outSnapshot, QString& outError) const {
    const QFileInfo info(filePath);
    if (!info.exists() || !info.isFile()) {
        outError = QString("File does not exist: %1").arg(filePath);
        return false;
    }

    const QString ext = info.suffix().toLower();
    if (ext != QStringLiteral("stl")) {
        outError = QString("Direct synchronous loader supports '.stl' only (got '.%1'); use ABI v2.2 multi-format importer.")
                       .arg(ext);
        return false;
    }

    if (!buildSnapshotFromStlFile(info.absoluteFilePath(),
                                  info.absoluteFilePath(),
                                  MARC_MESH_FORMAT_STL,
                                  MARC_POV_AXIS_PRESERVE_XYZ,
                                  0.0,
                                  QString(),
                                  outSnapshot,
                                  outError)) {
        return false;
    }

    m_lastModelDirectory = info.absolutePath();
    outSnapshot.transform.zLift = 0.0;
    outSnapshot.transform.translation = computeNonOverlappingSpawnTranslation(outSnapshot.rawBounds, 0.0);
    return true;
}

Aabb3 BuildPlateScene::computeExactWorldBounds(vtkPolyData* mesh, const Aabb3& rawBounds, const Mat4& worldMatrix) {
    if (!mesh || !mesh->GetPoints() || mesh->GetNumberOfPoints() == 0) {
        return TransformMath::transformAabb(rawBounds, worldMatrix);
    }

    vtkPoints* pts = mesh->GetPoints();
    const vtkIdType n = pts->GetNumberOfPoints();

    Aabb3 out;
    out.minX = out.minY = out.minZ =  std::numeric_limits<double>::infinity();
    out.maxX = out.maxY = out.maxZ = -std::numeric_limits<double>::infinity();

    double p[3];
    for (vtkIdType i = 0; i < n; ++i) {
        pts->GetPoint(i, p);
        const double wx = worldMatrix[0] * p[0] + worldMatrix[1] * p[1] + worldMatrix[2]  * p[2] + worldMatrix[3];
        const double wy = worldMatrix[4] * p[0] + worldMatrix[5] * p[1] + worldMatrix[6]  * p[2] + worldMatrix[7];
        const double wz = worldMatrix[8] * p[0] + worldMatrix[9] * p[1] + worldMatrix[10] * p[2] + worldMatrix[11];

        if (wx < out.minX) out.minX = wx;
        if (wx > out.maxX) out.maxX = wx;
        if (wy < out.minY) out.minY = wy;
        if (wy > out.maxY) out.maxY = wy;
        if (wz < out.minZ) out.minZ = wz;
        if (wz > out.maxZ) out.maxZ = wz;
    }
    return out;
}

PartId BuildPlateScene::insertPartFromSnapshot(const PartSnapshot& snapshot, bool selectInserted) {
    PartId id = (snapshot.id > 0 && m_parts.find(snapshot.id) == m_parts.end())
                    ? snapshot.id
                    : allocateNextId();
    if (id >= m_nextId) {
        m_nextId = id + 1;
    }

    auto partPtr = std::make_unique<ScenePart>();
    partPtr->id = id;
    partPtr->name = snapshot.name;
    partPtr->sourceFilePath = snapshot.sourceFilePath;
    partPtr->previewProxyStlPath = snapshot.previewProxyStlPath;
    partPtr->inputFormat = snapshot.inputFormat;
    partPtr->povAxisMode = snapshot.povAxisMode;
    partPtr->unitScaleOverride = snapshot.unitScaleOverride;
    partPtr->mesh = snapshot.mesh;
    partPtr->rawBounds = snapshot.rawBounds;
    partPtr->triangleCount = snapshot.triangleCount;
    partPtr->volumeMm3 = snapshot.volumeMm3;
    partPtr->transform = snapshot.transform;
    partPtr->transform.rotationQuat = TransformMath::normalizeQuat(partPtr->transform.rotationQuat);
    partPtr->visible = snapshot.visible;
    partPtr->configOverrides = snapshot.configOverrides;
    Config::BuildConfig::sanitizeOverrides(partPtr->configOverrides, nullptr);

    const Mat4 M = TransformMath::toWorldMatrix(partPtr->transform, partPtr->rawBounds.center());
    partPtr->worldBounds = computeExactWorldBounds(partPtr->mesh, partPtr->rawBounds, M);
    partPtr->transform.zLift = std::max(0.0, partPtr->worldBounds.minZ);

    m_parts[id] = std::move(partPtr);
    m_partOrder.push_back(id);

    if (m_parts[id]->hasCustomConfig()) {
        QString cfgPath, cfgErr;
        materializePartConfigFile(id, cfgPath, cfgErr);
    }

    recomputeValidation();
    emit partAdded(id);

    if (selectInserted) {
        selectSingle(id);
    }
    return id;
}

void BuildPlateScene::releaseProxyIfUnreferenced(const QString& proxyPath, PartId ignoringPartId) {
    if (proxyPath.isEmpty()) {
        return;
    }
    for (const auto& kv : m_parts) {
        if (kv.first != ignoringPartId && kv.second && kv.second->previewProxyStlPath == proxyPath) {
            return;
        }
    }
    emit proxyFileReleased(proxyPath);
}

bool BuildPlateScene::removePart(PartId id) {
    auto it = m_parts.find(id);
    if (it == m_parts.end()) {
        return false;
    }

    QString proxyToRelease;
    if (it->second) {
        proxyToRelease = it->second->previewProxyStlPath;
        if (!it->second->attachedConfigFilePath.isEmpty()) {
            QFile::remove(it->second->attachedConfigFilePath);
        }
    }

    const bool wasSelected = m_selectedIds.remove(id);
    m_selectedOrder.removeAll(id);

    m_partOrder.erase(std::remove(m_partOrder.begin(), m_partOrder.end(), id), m_partOrder.end());
    m_parts.erase(it);

    releaseProxyIfUnreferenced(proxyToRelease);

    if (wasSelected) {
        emit selectionChanged(m_selectedOrder);
    }
    recomputeValidation();
    emit partRemoved(id);
    return true;
}

void BuildPlateScene::clearAllParts() {
    if (m_parts.empty()) {
        return;
    }
    QStringList proxiesToRelease;
    for (const auto& kv : m_parts) {
        if (kv.second) {
            if (!kv.second->attachedConfigFilePath.isEmpty()) {
                QFile::remove(kv.second->attachedConfigFilePath);
            }
            if (!kv.second->previewProxyStlPath.isEmpty() &&
                !proxiesToRelease.contains(kv.second->previewProxyStlPath)) {
                proxiesToRelease.push_back(kv.second->previewProxyStlPath);
            }
        }
    }
    m_selectedIds.clear();
    m_selectedOrder.clear();
    m_partOrder.clear();
    m_parts.clear();
    m_warningPartCount = 0;

    for (const QString& proxy : proxiesToRelease) {
        emit proxyFileReleased(proxy);
    }

    emit selectionChanged(m_selectedOrder);
    emit validationChanged();
    emit sceneCleared();
}

bool BuildPlateScene::updatePartImportOptionsAndMesh(PartId id,
                                                     MarcMeshFormat inputFormat,
                                                     MarcPovAxisMode povAxisMode,
                                                     double unitScaleOverride,
                                                     vtkSmartPointer<vtkPolyData> newMesh,
                                                     const Aabb3& newRawBounds,
                                                     std::uint64_t triangleCount,
                                                     double volumeMm3,
                                                     const QString& newPreviewProxyPath) {
    auto it = m_parts.find(id);
    if (it == m_parts.end() || !it->second || !newMesh) {
        return false;
    }

    ScenePart* p = it->second.get();
    const Vec3 prevWorldCenter = p->worldBounds.center();
    const double prevZLift = std::max(0.0, p->transform.zLift);
    const QString oldProxy = p->previewProxyStlPath;

    p->inputFormat = inputFormat;
    p->povAxisMode = povAxisMode;
    p->unitScaleOverride = unitScaleOverride;
    p->mesh = std::move(newMesh);
    p->rawBounds = newRawBounds;
    p->triangleCount = triangleCount;
    p->volumeMm3 = volumeMm3;
    p->previewProxyStlPath = newPreviewProxyPath;

    if (!oldProxy.isEmpty() && oldProxy != newPreviewProxyPath) {
        releaseProxyIfUnreferenced(oldProxy, id);
    }

    // Re-anchor around the previous build-plate XY center and Z lift >= 0
    p->transform = computeWorldPositionTransform(id, p->transform, prevWorldCenter[0], prevWorldCenter[1], prevZLift);
    const Mat4 M = TransformMath::toWorldMatrix(p->transform, p->rawBounds.center());
    p->worldBounds = computeExactWorldBounds(p->mesh, p->rawBounds, M);
    p->transform.zLift = std::max(0.0, p->worldBounds.minZ);
    ++p->transformEpoch;

    bool supportInvalidated = false;
    if (p->support.mesh != nullptr && p->support.state != PartSupportState::Stale) {
        p->support.state = PartSupportState::Stale;
        supportInvalidated = true;
    } else if (p->support.mesh == nullptr && p->support.state == PartSupportState::Generating) {
        p->support.state = PartSupportState::None;
        supportInvalidated = true;
    }

    recomputeValidation();
    emit partTransformChanged(id);
    if (supportInvalidated) {
        emit partSupportChanged(id);
    }
    return true;
}

const ScenePart* BuildPlateScene::part(PartId id) const {
    auto it = m_parts.find(id);
    return (it != m_parts.end()) ? it->second.get() : nullptr;
}

std::vector<const ScenePart*> BuildPlateScene::allPartsOrdered() const {
    std::vector<const ScenePart*> result;
    result.reserve(m_partOrder.size());
    for (PartId id : m_partOrder) {
        if (const ScenePart* p = part(id)) {
            result.push_back(p);
        }
    }
    return result;
}

PartSnapshot BuildPlateScene::snapshotPart(PartId id) const {
    PartSnapshot snap{};
    const ScenePart* p = part(id);
    if (!p) {
        return snap;
    }
    snap.id = p->id;
    snap.name = p->name;
    snap.sourceFilePath = p->sourceFilePath;
    snap.previewProxyStlPath = p->previewProxyStlPath;
    snap.inputFormat = p->inputFormat;
    snap.povAxisMode = p->povAxisMode;
    snap.unitScaleOverride = p->unitScaleOverride;
    snap.mesh = p->mesh;
    snap.rawBounds = p->rawBounds;
    snap.triangleCount = p->triangleCount;
    snap.volumeMm3 = p->volumeMm3;
    snap.transform = p->transform;
    snap.visible = p->visible;
    snap.configOverrides = p->configOverrides;
    return snap;
}

QList<PartId> BuildPlateScene::selectedPartIds() const {
    return m_selectedOrder;
}

PartId BuildPlateScene::primarySelectedPartId() const {
    return m_selectedOrder.isEmpty() ? -1 : m_selectedOrder.back();
}

void BuildPlateScene::setSelection(const QList<PartId>& ids) {
    QList<PartId> filtered;
    QSet<PartId> newSet;
    for (PartId id : ids) {
        if (m_parts.find(id) != m_parts.end() && !newSet.contains(id)) {
            newSet.insert(id);
            filtered.push_back(id);
        }
    }
    if (filtered == m_selectedOrder) {
        return;
    }
    m_selectedOrder = filtered;
    m_selectedIds = newSet;
    emit selectionChanged(m_selectedOrder);
}

void BuildPlateScene::selectSingle(PartId id) {
    if (m_parts.find(id) == m_parts.end()) {
        clearSelection();
        return;
    }
    setSelection({id});
}

void BuildPlateScene::toggleSelection(PartId id) {
    if (m_parts.find(id) == m_parts.end()) {
        return;
    }
    QList<PartId> next = m_selectedOrder;
    if (m_selectedIds.contains(id)) {
        next.removeAll(id);
    } else {
        next.push_back(id);
    }
    setSelection(next);
}

void BuildPlateScene::selectAll() {
    QList<PartId> all;
    for (PartId id : m_partOrder) {
        all.push_back(id);
    }
    setSelection(all);
}

void BuildPlateScene::clearSelection() {
    if (m_selectedOrder.isEmpty()) {
        return;
    }
    m_selectedOrder.clear();
    m_selectedIds.clear();
    emit selectionChanged(m_selectedOrder);
}

bool BuildPlateScene::selectionWorldBounds(Aabb3& outBounds) const {
    if (m_selectedOrder.isEmpty()) {
        return false;
    }

    outBounds.minX = outBounds.minY = outBounds.minZ =  std::numeric_limits<double>::infinity();
    outBounds.maxX = outBounds.maxY = outBounds.maxZ = -std::numeric_limits<double>::infinity();

    bool found = false;
    for (PartId id : m_selectedOrder) {
        const ScenePart* p = part(id);
        if (!p) continue;
        found = true;
        outBounds.minX = std::min(outBounds.minX, p->worldBounds.minX);
        outBounds.maxX = std::max(outBounds.maxX, p->worldBounds.maxX);
        outBounds.minY = std::min(outBounds.minY, p->worldBounds.minY);
        outBounds.maxY = std::max(outBounds.maxY, p->worldBounds.maxY);
        outBounds.minZ = std::min(outBounds.minZ, p->worldBounds.minZ);
        outBounds.maxZ = std::max(outBounds.maxZ, p->worldBounds.maxZ);
    }
    return found;
}

bool BuildPlateScene::setPartTransform(PartId id, const PartTransform& transform, bool autoValidate) {
    auto it = m_parts.find(id);
    if (it == m_parts.end()) {
        return false;
    }
    ScenePart* p = it->second.get();
    PartTransform normalized = transform;
    normalized.rotationQuat = TransformMath::normalizeQuat(normalized.rotationQuat);

    const bool changed = !p->transform.approximatelyEquals(normalized, 1e-6);

    p->transform = normalized;
    const Mat4 M = TransformMath::toWorldMatrix(p->transform, p->rawBounds.center());
    p->worldBounds = computeExactWorldBounds(p->mesh, p->rawBounds, M);
    p->transform.zLift = std::max(0.0, p->worldBounds.minZ);

    bool supportInvalidated = false;
    if (changed) {
        ++p->transformEpoch;
        if (p->support.mesh != nullptr && p->support.state != PartSupportState::Stale) {
            p->support.state = PartSupportState::Stale;
            supportInvalidated = true;
        } else if (p->support.mesh == nullptr && p->support.state == PartSupportState::Generating) {
            p->support.state = PartSupportState::None;
            supportInvalidated = true;
        }
    }

    if (autoValidate) {
        recomputeValidation();
    }
    emit partTransformChanged(id);
    if (supportInvalidated) {
        emit partSupportChanged(id);
    }
    return true;
}

bool BuildPlateScene::setPartsTransforms(const std::vector<std::pair<PartId, PartTransform>>& updates) {
    bool any = false;
    for (const auto& kv : updates) {
        if (setPartTransform(kv.first, kv.second, false)) {
            any = true;
        }
    }
    if (any) {
        recomputeValidation();
    }
    return any;
}

bool BuildPlateScene::setPartVisible(PartId id, bool visible) {
    auto it = m_parts.find(id);
    if (it == m_parts.end() || it->second->visible == visible) {
        return false;
    }
    it->second->visible = visible;
    recomputeValidation();
    emit partVisibilityChanged(id, visible);
    if (it->second->support.mesh != nullptr) {
        emit partSupportChanged(id);
    }
    return true;
}

bool BuildPlateScene::setPartSupportGenerating(PartId id) {
    auto it = m_parts.find(id);
    if (it == m_parts.end()) {
        return false;
    }
    ScenePart* p = it->second.get();
    p->support.state = PartSupportState::Generating;
    p->support.lastError.clear();
    emit partSupportChanged(id);
    return true;
}

void BuildPlateScene::setAllVisibleSupportsGenerating() {
    for (PartId id : m_partOrder) {
        auto it = m_parts.find(id);
        if (it != m_parts.end() && it->second->visible) {
            it->second->support.state = PartSupportState::Generating;
            it->second->support.lastError.clear();
            emit partSupportChanged(id);
        }
    }
}

bool BuildPlateScene::applyPartSupportOutput(const Infrastructure::MarcSupportMeshOutput& output) {
    auto it = m_parts.find(output.partId);
    if (it == m_parts.end()) {
        return false;
    }
    ScenePart* p = it->second.get();

    // Discard stale worker output if the part moved/rotated while the DLL job was running!
    if (output.transformEpoch != 0 && p->transformEpoch != output.transformEpoch) {
        return false;
    }

    if (!output.succeeded || !output.supportMesh) {
        p->support.state = PartSupportState::Error;
        p->support.lastError = output.errorMessage;
        emit partSupportChanged(p->id);
        return false;
    }

    p->support.state = PartSupportState::Fresh;
    p->support.coordinateFrame = output.coordinateFrame;
    p->support.mesh = output.supportMesh;
    p->support.bounds = output.supportBounds;
    p->support.triangleCount = output.triangleCount;
    p->support.overhangAreaMm2 = output.overhangAreaMm2;
    p->support.supportVolumeMm3 = output.supportVolumeMm3;
    p->support.sourceStlPath = output.supportStlPath;
    p->support.lastError.clear();

    emit partSupportChanged(p->id);
    return true;
}

bool BuildPlateScene::setPartSupportError(PartId id, const QString& errorMessage) {
    auto it = m_parts.find(id);
    if (it == m_parts.end()) {
        return false;
    }
    ScenePart* p = it->second.get();
    p->support.state = PartSupportState::Error;
    p->support.lastError = errorMessage;
    emit partSupportChanged(id);
    return true;
}

bool BuildPlateScene::attachManualSupportMesh(PartId id,
                                              vtkSmartPointer<vtkPolyData> mesh,
                                              const Aabb3& bounds,
                                              const QString& stlPath,
                                              MarcCoordinateFrame frame) {
    auto it = m_parts.find(id);
    if (it == m_parts.end() || !mesh) {
        return false;
    }
    ScenePart* p = it->second.get();
    p->support.state = PartSupportState::Fresh;
    p->support.coordinateFrame = frame;
    p->support.mesh = std::move(mesh);
    p->support.bounds = bounds;
    p->support.triangleCount = static_cast<std::uint64_t>(p->support.mesh->GetNumberOfPolys());
    p->support.sourceStlPath = stlPath;
    p->support.lastError.clear();
    emit partSupportChanged(id);
    return true;
}

bool BuildPlateScene::setPartSupportsVisible(PartId id, bool visible) {
    auto it = m_parts.find(id);
    if (it == m_parts.end() || it->second->support.visible == visible) {
        return false;
    }
    it->second->support.visible = visible;
    emit partSupportChanged(id);
    return true;
}

bool BuildPlateScene::clearPartSupports(PartId id) {
    auto it = m_parts.find(id);
    if (it == m_parts.end()) {
        return false;
    }
    ScenePart* p = it->second.get();
    if (p->support.state == PartSupportState::None && p->support.mesh == nullptr) {
        return false;
    }
    p->support = PartSupportData{};
    emit partSupportChanged(id);
    return true;
}

void BuildPlateScene::clearAllSupports() {
    for (PartId id : m_partOrder) {
        clearPartSupports(id);
    }
}

bool BuildPlateScene::materializePartConfigFile(PartId id, QString& outFilePath, QString& outError) {
    auto it = m_parts.find(id);
    if (it == m_parts.end() || !it->second) {
        outError = QStringLiteral("Part not found.");
        return false;
    }
    ScenePart& p = *it->second;
    if (p.configOverrides.empty()) {
        if (!p.attachedConfigFilePath.isEmpty()) {
            QFile::remove(p.attachedConfigFilePath);
            p.attachedConfigFilePath.clear();
        }
        outFilePath.clear();
        return true;
    }

    const Config::BuildConfig effective = Config::BuildConfig::resolveForPart(m_globalConfig, p.configOverrides);
    const QString targetPath = p.attachedConfigFilePath.isEmpty()
                                   ? computePartConfigPath(p)
                                   : p.attachedConfigFilePath;
    const QString header = QString("MarcSLM Per-Part Configuration for '%1' (Part ID #%2, %3 override%4)")
                               .arg(p.name)
                               .arg(p.id)
                               .arg(p.configOverrides.size())
                               .arg(p.configOverrides.size() == 1 ? "" : "s");

    if (!Infrastructure::JsoncConfigReader::writeBuildConfigJsonc(
            targetPath, effective, header, &p.configOverrides, outError)) {
        return false;
    }

    p.attachedConfigFilePath = targetPath;
    outFilePath = targetPath;
    return true;
}

bool BuildPlateScene::setPartConfigOverrides(PartId id, Config::BuildConfigOverrides overrides) {
    auto it = m_parts.find(id);
    if (it == m_parts.end() || !it->second) {
        return false;
    }
    ScenePart& p = *it->second;

    Config::BuildConfig::sanitizeOverrides(overrides, &m_globalConfig);
    if (p.configOverrides == overrides) {
        return false;
    }

    p.configOverrides = std::move(overrides);
    ++p.transformEpoch;

    QString writtenPath;
    QString writeErr;
    if (!materializePartConfigFile(id, writtenPath, writeErr)) {
        emit logMessage(QString("-Warning: Failed to save per-part config JSONC for '%1': %2")
                            .arg(p.name, writeErr));
    }

    if (p.support.mesh != nullptr && p.support.state != PartSupportState::Stale) {
        p.support.state = PartSupportState::Stale;
        emit partSupportChanged(id);
    }

    emit partConfigChanged(id);
    return true;
}

void BuildPlateScene::refreshAllPartConfigFiles() {
    for (PartId id : m_partOrder) {
        auto it = m_parts.find(id);
        if (!it->second || !it->second->hasCustomConfig()) {
            continue;
        }
        ++it->second->transformEpoch;
        QString outPath, outErr;
        if (!materializePartConfigFile(id, outPath, outErr)) {
            emit logMessage(QString("-Warning: Failed to refresh per-part config for '%1': %2")
                                .arg(it->second->name, outErr));
        }
        if (it->second->support.mesh != nullptr && it->second->support.state != PartSupportState::Stale) {
            it->second->support.state = PartSupportState::Stale;
            emit partSupportChanged(id);
        }
        emit partConfigChanged(id);
    }
}

PartTransform BuildPlateScene::computeDroppedToPlateTransform(PartId id, const PartTransform& candidate) const {
    const ScenePart* p = part(id);
    if (!p) {
        return candidate;
    }
    PartTransform result = candidate;
    result.zLift = std::max(0.0, result.zLift);
    result.rotationQuat = TransformMath::normalizeQuat(result.rotationQuat);
    const Mat4 M = TransformMath::toWorldMatrix(result, p->rawBounds.center());
    const Aabb3 wb = computeExactWorldBounds(p->mesh, p->rawBounds, M);
    const double deltaZ = result.zLift - wb.minZ;
    result.translation[2] += deltaZ;
    return result;
}

PartTransform BuildPlateScene::computeClampedAbovePlateTransform(PartId id,
                                                                 const PartTransform& candidate,
                                                                 bool syncZLiftFromMinZ) const {
    const ScenePart* p = part(id);
    if (!p) {
        return candidate;
    }
    PartTransform result = candidate;
    result.rotationQuat = TransformMath::normalizeQuat(result.rotationQuat);
    const Mat4 M = TransformMath::toWorldMatrix(result, p->rawBounds.center());
    const Aabb3 wb = computeExactWorldBounds(p->mesh, p->rawBounds, M);

    double finalMinZ = wb.minZ;
    if (finalMinZ < 0.0) {
        result.translation[2] += (-finalMinZ);
        finalMinZ = 0.0;
    }
    if (syncZLiftFromMinZ) {
        result.zLift = std::max(0.0, finalMinZ);
    }
    return result;
}

PartTransform BuildPlateScene::computeWorldPositionTransform(PartId id,
                                                             const PartTransform& base,
                                                             double targetWorldCenterX,
                                                             double targetWorldCenterY,
                                                             double targetWorldMinZ) const {
    const ScenePart* p = part(id);
    if (!p) {
        return base;
    }
    PartTransform result = base;
    result.rotationQuat = TransformMath::normalizeQuat(result.rotationQuat);
    const Mat4 M = TransformMath::toWorldMatrix(result, p->rawBounds.center());
    const Aabb3 wb = computeExactWorldBounds(p->mesh, p->rawBounds, M);
    const Vec3 wc = wb.center();

    const double clampedZ = std::max(0.0, targetWorldMinZ);
    result.translation[0] += (targetWorldCenterX - wc[0]);
    result.translation[1] += (targetWorldCenterY - wc[1]);
    result.translation[2] += (clampedZ - wb.minZ);
    result.zLift = clampedZ;
    return result;
}

PartTransform BuildPlateScene::computeCenteredOnPlateTransform(PartId id, const PartTransform& candidate) const {
    const ScenePart* p = part(id);
    if (!p) {
        return candidate;
    }
    PartTransform result = candidate;
    result.zLift = std::max(0.0, result.zLift);
    result.rotationQuat = TransformMath::normalizeQuat(result.rotationQuat);
    const Mat4 M = TransformMath::toWorldMatrix(result, p->rawBounds.center());
    const Aabb3 wb = computeExactWorldBounds(p->mesh, p->rawBounds, M);
    const Vec3 wc = wb.center();
    result.translation[0] -= wc[0];
    result.translation[1] -= wc[1];
    result.translation[2] += (result.zLift - wb.minZ);
    return result;
}

PartTransform BuildPlateScene::computeLayFlatTransform(PartId id, const Vec3& pickedWorldNormal) const {
    const ScenePart* p = part(id);
    if (!p) {
        return {};
    }
    const Quat alignQuat = TransformMath::shortestArcQuat(pickedWorldNormal, {0.0, 0.0, -1.0});
    PartTransform next = p->transform;
    next.rotationQuat = TransformMath::multiplyQuat(alignQuat, p->transform.rotationQuat);
    return computeDroppedToPlateTransform(id, next);
}

Vec3 BuildPlateScene::computeNonOverlappingSpawnTranslation(const Aabb3& rawBounds, double zLift) const {
    const Vec3 c0 = rawBounds.center();
    const Vec3 sz = rawBounds.size();
    const double baseTz = std::max(0.0, zLift) - rawBounds.minZ;

    if (m_parts.empty()) {
        return {-c0[0], -c0[1], baseTz};
    }

    constexpr double clearance = 5.0;
    const double halfW = sz[0] * 0.5 + clearance;
    const double halfD = sz[1] * 0.5 + clearance;

    auto overlapsAny = [&](double cx, double cy) {
        for (PartId pid : m_partOrder) {
            const ScenePart* other = part(pid);
            if (!other || !other->visible) continue;
            const Aabb3& b = other->worldBounds;
            const bool sepX = (cx + halfW < b.minX) || (cx - halfW > b.maxX);
            const bool sepY = (cy + halfD < b.minY) || (cy - halfD > b.maxY);
            if (!sepX && !sepY) {
                return true;
            }
        }
        return false;
    };

    if (!overlapsAny(0.0, 0.0)) {
        return {-c0[0], -c0[1], baseTz};
    }

    const double step = std::max(12.0, std::min(sz[0], sz[1]) * 0.5);
    for (int ring = 1; ring <= 25; ++ring) {
        const double r = ring * step;
        const int samples = 8 * ring;
        for (int s = 0; s < samples; ++s) {
            const double ang = (2.0 * TransformMath::kPi * s) / samples;
            const double cx = r * std::cos(ang);
            const double cy = r * std::sin(ang);
            if (std::hypot(cx, cy) + std::max(sz[0], sz[1]) * 0.5 <= m_plateRadius * 0.95) {
                if (!overlapsAny(cx, cy)) {
                    return {cx - c0[0], cy - c0[1], baseTz};
                }
            }
        }
    }

    return {-c0[0] + 15.0 * static_cast<double>(m_parts.size()), -c0[1], baseTz};
}

std::vector<std::pair<PartId, PartTransform>> BuildPlateScene::computeAutoArrangeTransforms(double spacingMm) const {
    struct Item {
        PartId id;
        PartTransform baseTransform;
        Aabb3 currentWorldBounds;
        double width;
        double depth;
    };

    std::vector<Item> items;
    for (PartId id : m_partOrder) {
        const ScenePart* p = part(id);
        if (!p || !p->visible) continue;
        PartTransform dropped = computeDroppedToPlateTransform(id, p->transform);
        const Mat4 M = TransformMath::toWorldMatrix(dropped, p->rawBounds.center());
        const Aabb3 wb = computeExactWorldBounds(p->mesh, p->rawBounds, M);
        items.push_back({id, dropped, wb, wb.maxX - wb.minX, wb.maxY - wb.minY});
    }

    std::vector<std::pair<PartId, PartTransform>> out;
    if (items.empty()) {
        return out;
    }

    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) {
        return (a.width * a.depth) > (b.width * b.depth);
    });

    const double maxRowWidth = m_plateRadius * 1.414;
    double cursorX = 0.0;
    double cursorY = 0.0;
    double rowDepth = 0.0;

    struct PlacedOffset {
        std::size_t idx;
        double targetMinX;
        double targetMinY;
    };
    std::vector<PlacedOffset> placed;
    placed.reserve(items.size());

    double totalMinX = 0.0, totalMaxX = 0.0, totalMinY = 0.0, totalMaxY = 0.0;

    for (std::size_t i = 0; i < items.size(); ++i) {
        const auto& it = items[i];
        if (i > 0 && (cursorX + it.width > maxRowWidth)) {
            cursorX = 0.0;
            cursorY += rowDepth + spacingMm;
            rowDepth = 0.0;
        }
        placed.push_back({i, cursorX, cursorY});
        totalMaxX = std::max(totalMaxX, cursorX + it.width);
        totalMaxY = std::max(totalMaxY, cursorY + it.depth);
        cursorX += it.width + spacingMm;
        rowDepth = std::max(rowDepth, it.depth);
    }

    const double groupCenterX = (totalMinX + totalMaxX) * 0.5;
    const double groupCenterY = (totalMinY + totalMaxY) * 0.5;

    for (const auto& pl : placed) {
        const auto& it = items[pl.idx];
        PartTransform next = it.baseTransform;
        const double desiredMinX = pl.targetMinX - groupCenterX;
        const double desiredMinY = pl.targetMinY - groupCenterY;
        next.translation[0] += (desiredMinX - it.currentWorldBounds.minX);
        next.translation[1] += (desiredMinY - it.currentWorldBounds.minY);
        out.emplace_back(it.id, next);
    }
    return out;
}

void BuildPlateScene::recomputeValidation() {
    bool anyFlagChanged = false;
    int warnings = 0;
    constexpr double zEps = -1e-3;
    const double rSqMax = m_plateRadius * m_plateRadius;

    for (PartId id : m_partOrder) {
        ScenePart* p = m_parts[id].get();
        PartValidationFlags flags{};

        if (p->visible) {
            const Aabb3& wb = p->worldBounds;
            flags.belowBuildPlate = (wb.minZ < zEps);
            flags.aboveMaxHeight = (wb.maxZ > m_maxBuildHeight + 1e-3);

            const std::array<std::pair<double, double>, 4> xyCorners = {{
                {wb.minX, wb.minY}, {wb.minX, wb.maxY}, {wb.maxX, wb.minY}, {wb.maxX, wb.maxY}
            }};
            bool cornerOutside = false;
            for (const auto& c : xyCorners) {
                if (c.first * c.first + c.second * c.second > rSqMax + 1e-3) {
                    cornerOutside = true;
                    break;
                }
            }
            if (cornerOutside && p->mesh && p->mesh->GetPoints()) {
                const Mat4 M = TransformMath::toWorldMatrix(p->transform, p->rawBounds.center());
                vtkPoints* pts = p->mesh->GetPoints();
                const vtkIdType n = pts->GetNumberOfPoints();
                double pt[3];
                for (vtkIdType vi = 0; vi < n; ++vi) {
                    pts->GetPoint(vi, pt);
                    const double wx = M[0] * pt[0] + M[1] * pt[1] + M[2] * pt[2] + M[3];
                    const double wy = M[4] * pt[0] + M[5] * pt[1] + M[6] * pt[2] + M[7];
                    if (wx * wx + wy * wy > rSqMax + 1e-3) {
                        flags.outOfRadius = true;
                        break;
                    }
                }
            } else {
                flags.outOfRadius = cornerOutside;
            }
        }

        if (p->validation != flags) {
            p->validation = flags;
            anyFlagChanged = true;
        }
    }

    for (std::size_t i = 0; i < m_partOrder.size(); ++i) {
        ScenePart* a = m_parts[m_partOrder[i]].get();
        if (!a->visible) continue;
        for (std::size_t j = i + 1; j < m_partOrder.size(); ++j) {
            ScenePart* b = m_parts[m_partOrder[j]].get();
            if (!b->visible) continue;

            const Aabb3& ba = a->worldBounds;
            const Aabb3& bb = b->worldBounds;
            const bool overlapX = (ba.minX < bb.maxX - 1e-3) && (ba.maxX > bb.minX + 1e-3);
            const bool overlapY = (ba.minY < bb.maxY - 1e-3) && (ba.maxY > bb.minY + 1e-3);
            const bool overlapZ = (ba.minZ < bb.maxZ - 1e-3) && (ba.maxZ > bb.minZ + 1e-3);
            if (overlapX && overlapY && overlapZ) {
                if (!a->validation.colliding) { a->validation.colliding = true; anyFlagChanged = true; }
                if (!b->validation.colliding) { b->validation.colliding = true; anyFlagChanged = true; }
            }
        }
    }

    for (PartId id : m_partOrder) {
        if (m_parts[id]->visible && m_parts[id]->validation.hasWarning()) {
            ++warnings;
        }
    }

    if (anyFlagChanged || warnings != m_warningPartCount) {
        m_warningPartCount = warnings;
        emit validationChanged();
    }
}

QString BuildPlateScene::validationSummaryText() const {
    if (m_parts.empty()) {
        return "Build Plate Empty";
    }
    if (m_warningPartCount == 0) {
        return QString("Build Plate Valid (%1 part%2)").arg(m_parts.size()).arg(m_parts.size() == 1 ? "" : "s");
    }
    return QString("Warning: %1 part%2 out-of-bounds or overlapping")
        .arg(m_warningPartCount)
        .arg(m_warningPartCount == 1 ? "" : "s");
}

std::vector<Infrastructure::MarcJobModelSpec> BuildPlateScene::createMarcJobSnapshot(
    const QString& buildConfigPath,
    const QString& stylesConfigPath,
    const QString& stagingDir,
    QString& outError,
    bool useV3UnboundedPaths) const {
    std::vector<Infrastructure::MarcJobModelSpec> snapshot;

    constexpr std::size_t maxPathLen = MARC_MAX_PATH_LEN - 1u;
    const QString effectiveBuildCfg = QDir::toNativeSeparators(buildConfigPath);
    const QString effectiveStylesCfg = QDir::toNativeSeparators(stylesConfigPath);

    if (!useV3UnboundedPaths &&
        (static_cast<std::size_t>(effectiveBuildCfg.toUtf8().size()) > maxPathLen ||
         static_cast<std::size_t>(effectiveStylesCfg.toUtf8().size()) > maxPathLen)) {
        outError = QString("Config JSON path exceeds %1-byte V2.0 DLL buffer limit.").arg(maxPathLen);
        return {};
    }

    // Count stem occurrences across visible parts so duplicated models ALWAYS get unique
    // staged filenames and never collide on exported support STL filenames.
    std::unordered_map<std::string, int> stemCounts;
    for (PartId id : m_partOrder) {
        const ScenePart* p = part(id);
        if (p && p->visible) {
            const std::string stemLower = QFileInfo(p->sourceFilePath).completeBaseName().toLower().toStdString();
            ++stemCounts[stemLower];
        }
    }

    for (PartId id : m_partOrder) {
        const ScenePart* p = part(id);
        if (!p || !p->visible) {
            continue;
        }

        const QFileInfo srcInfo(p->sourceFilePath);
        QString effectiveModelPath = QDir::toNativeSeparators(p->sourceFilePath);
        MarcMeshFormat effectiveFormat = p->inputFormat;
        MarcPovAxisMode effectivePovAxis = p->povAxisMode;
        double effectiveUnitScale = p->unitScaleOverride;

        const QString ext = srcInfo.suffix().toLower();
        const std::string stemLower = srcInfo.completeBaseName().toLower().toStdString();
        const bool duplicateStem = (stemCounts[stemLower] > 1);
        const bool srcExists = srcInfo.exists() && srcInfo.isFile();

        const ExplicitPlacementParams explicitParams =
            TransformMath::toExplicitPlacementParams(p->transform, p->worldBounds);

        if (useV3UnboundedPaths) {
            // Under ABI v2.2 set_models_v3: pass canonical source path directly unless duplicate stems
            // require a collision-free copy `p<id>.<orig_ext>` (or if original disk file disappeared).
            if (!srcExists) {
                QDir dir(stagingDir);
                if (!dir.exists() && !dir.mkpath(".")) {
                    outError = QString("Failed to create temporary staging folder: %1").arg(stagingDir);
                    return {};
                }
                const QString stagedStl = QDir::toNativeSeparators(dir.filePath(QString("p%1.stl").arg(p->id)));
                auto writer = vtkSmartPointer<vtkSTLWriter>::New();
                writer->SetFileName(stagedStl.toUtf8().constData());
                writer->SetFileTypeToBinary();
                writer->SetInputData(p->mesh);
                if (writer->Write() != 1) {
                    outError = QString("Failed to write temporary staged mesh for '%1'.").arg(p->name);
                    return {};
                }
                effectiveModelPath = stagedStl;
                effectiveFormat = MARC_MESH_FORMAT_STL;
                effectiveUnitScale = 0.0; // p->mesh is already scaled to mm
            } else if (duplicateStem) {
                QDir dir(stagingDir);
                if (!dir.exists() && !dir.mkpath(".")) {
                    outError = QString("Failed to create temporary staging folder: %1").arg(stagingDir);
                    return {};
                }
                QString suffixWithDot = QStringLiteral(".") + ext;
                if (p->sourceFilePath.endsWith(QStringLiteral(".amf.xml"), Qt::CaseInsensitive)) {
                    suffixWithDot = QStringLiteral(".amf.xml");
                } else if (ext.isEmpty()) {
                    suffixWithDot = QString::fromUtf8(Core::Io::formatPrimaryExtension(p->inputFormat));
                }
                const QString stagedNative = QDir::toNativeSeparators(
                    dir.filePath(QString("p%1%2").arg(p->id).arg(suffixWithDot)));
                if (QFile::exists(stagedNative)) {
                    QFile::remove(stagedNative);
                }
                if (!QFile::copy(srcInfo.absoluteFilePath(), stagedNative)) {
                    outError = QString("Failed to stage duplicate-stem model copy for '%1'.").arg(p->name);
                    return {};
                }
                effectiveModelPath = stagedNative;
            }
        } else {
            // ABI v2.0-v2.1 fallback: 511-byte path cap and binary STL staging
            const bool pathTooLong = (static_cast<std::size_t>(effectiveModelPath.toUtf8().size()) > maxPathLen);
            const bool needsStaging = !srcExists || duplicateStem || (ext != QStringLiteral("stl")) ||
                                      pathTooLong || (p->unitScaleOverride > 0.0);
            if (needsStaging) {
                QDir dir(stagingDir);
                if (!dir.exists() && !dir.mkpath(".")) {
                    outError = QString("Failed to create temporary STL staging folder: %1").arg(stagingDir);
                    return {};
                }
                const QString stagedFile = QDir::toNativeSeparators(dir.filePath(QString("p%1.stl").arg(p->id)));
                if (static_cast<std::size_t>(stagedFile.toUtf8().size()) > maxPathLen) {
                    outError = QString("Staged STL path exceeds %1-byte V2.0 DLL buffer limit: %2")
                                   .arg(maxPathLen)
                                   .arg(stagedFile);
                    return {};
                }

                auto writer = vtkSmartPointer<vtkSTLWriter>::New();
                writer->SetFileName(stagedFile.toUtf8().constData());
                writer->SetFileTypeToBinary();
                writer->SetInputData(p->mesh);
                if (writer->Write() != 1) {
                    outError = QString("Failed to write temporary staged STL for '%1'.").arg(p->name);
                    return {};
                }
                effectiveModelPath = stagedFile;
                effectiveFormat = MARC_MESH_FORMAT_STL;
                effectiveUnitScale = 0.0;
            }
        }

        QString partBuildCfg = effectiveBuildCfg;
        bool hasCustomCfg = false;
        if (p->hasCustomConfig()) {
            QString materializedPath;
            QString matErr;
            if (!const_cast<BuildPlateScene*>(this)->materializePartConfigFile(p->id, materializedPath, matErr)) {
                outError = QString("Failed to write per-part config JSONC for '%1': %2").arg(p->name, matErr);
                return {};
            }
            partBuildCfg = QDir::toNativeSeparators(materializedPath);
            if (!useV3UnboundedPaths &&
                static_cast<std::size_t>(partBuildCfg.toUtf8().size()) > maxPathLen) {
                outError = QString("Per-part config path exceeds %1-byte V2.0 DLL buffer limit: %2")
                               .arg(maxPathLen)
                               .arg(partBuildCfg);
                return {};
            }
            hasCustomCfg = true;
        }

        const bool unifiedStyles =
            (QDir::cleanPath(stylesConfigPath).compare(QDir::cleanPath(buildConfigPath), Qt::CaseInsensitive) == 0);

        Infrastructure::MarcJobModelSpec spec;
        spec.partId = static_cast<std::int32_t>(p->id);
        spec.transformEpoch = p->transformEpoch;
        spec.partName = p->name;
        spec.originalStem = srcInfo.completeBaseName();
        spec.effectiveStlPath = effectiveModelPath;
        spec.buildConfigPath = partBuildCfg;
        spec.stylesConfigPath = (hasCustomCfg && unifiedStyles) ? partBuildCfg : effectiveStylesCfg;
        spec.expectedWorldBounds = p->worldBounds;
        spec.explicitPlacement = explicitParams;
        spec.generateSupports = true;
        spec.hasPerPartConfig = hasCustomCfg;
        spec.inputFormat = effectiveFormat;
        spec.povAxisMode = effectivePovAxis;
        spec.unitScaleOverride = effectiveUnitScale;

        snapshot.push_back(std::move(spec));
    }

    return snapshot;
}

bool BuildPlateScene::createSingleModelJobSpec(PartId id,
                                               const QString& globalBuildConfigPath,
                                               Infrastructure::MarcJobModelSpec& outSpec,
                                               QString& outError) const {
    const ScenePart* p = part(id);
    if (!p) {
        outError = QStringLiteral("Selected build-plate part no longer exists.");
        return false;
    }

    const QFileInfo srcInfo(p->sourceFilePath);
    if (!srcInfo.exists() || !srcInfo.isFile()) {
        outError = QString("Original source mesh file was not found on disk: %1").arg(p->sourceFilePath);
        return false;
    }

    QString partBuildCfg = QDir::toNativeSeparators(globalBuildConfigPath);
    bool hasCustomCfg = false;
    if (p->hasCustomConfig()) {
        QString materializedPath;
        QString matErr;
        if (const_cast<BuildPlateScene*>(this)->materializePartConfigFile(p->id, materializedPath, matErr)) {
            partBuildCfg = QDir::toNativeSeparators(materializedPath);
            hasCustomCfg = true;
        }
    }

    outSpec = Infrastructure::MarcJobModelSpec{};
    outSpec.partId = static_cast<std::int32_t>(p->id);
    outSpec.transformEpoch = p->transformEpoch;
    outSpec.partName = p->name;
    outSpec.originalStem = srcInfo.completeBaseName();
    outSpec.effectiveStlPath = QDir::toNativeSeparators(srcInfo.absoluteFilePath());
    outSpec.buildConfigPath = partBuildCfg;
    outSpec.stylesConfigPath = partBuildCfg;
    outSpec.expectedWorldBounds = p->worldBounds;
    outSpec.explicitPlacement = TransformMath::toExplicitPlacementParams(p->transform, p->worldBounds);
    outSpec.generateSupports = false;
    outSpec.hasPerPartConfig = hasCustomCfg;
    outSpec.inputFormat = p->inputFormat;
    outSpec.povAxisMode = p->povAxisMode;
    outSpec.unitScaleOverride = p->unitScaleOverride;
    return true;
}

} // namespace Scene
} // namespace MarcSLM
