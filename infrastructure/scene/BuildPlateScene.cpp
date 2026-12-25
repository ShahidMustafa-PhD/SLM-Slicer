#include "BuildPlateScene.hpp"

#include <QDir>
#include <QFileInfo>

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

bool BuildPlateScene::loadMeshFile(const QString& filePath, PartSnapshot& outSnapshot, QString& outError) const {
    const QFileInfo info(filePath);
    if (!info.exists() || !info.isFile()) {
        outError = QString("File does not exist: %1").arg(filePath);
        return false;
    }

    const QString ext = info.suffix().toLower();
    vtkSmartPointer<vtkPolyData> rawOutput;

    if (ext == "stl") {
        auto reader = vtkSmartPointer<vtkSTLReader>::New();
        reader->SetFileName(filePath.toUtf8().constData());
        reader->Update();
        rawOutput = reader->GetOutput();
    } else {
        outError = QString("Unsupported 3D mesh format '.%1' (supported: .stl).").arg(ext);
        return false;
    }

    if (!rawOutput || rawOutput->GetNumberOfPoints() == 0 || rawOutput->GetNumberOfCells() == 0) {
        outError = QString("Mesh file contains 0 triangles or could not be parsed: %1").arg(info.fileName());
        return false;
    }

    auto triFilter = vtkSmartPointer<vtkTriangleFilter>::New();
    triFilter->SetInputData(rawOutput);
    triFilter->Update();

    auto cleanMesh = vtkSmartPointer<vtkPolyData>::New();
    cleanMesh->DeepCopy(triFilter->GetOutput());

    if (cleanMesh->GetNumberOfPolys() == 0) {
        outError = QString("Mesh contains no valid triangular facets: %1").arg(info.fileName());
        return false;
    }

    double b[6] = {0, 0, 0, 0, 0, 0};
    cleanMesh->GetBounds(b);

    double volMm3 = 0.0;
    auto massProps = vtkSmartPointer<vtkMassProperties>::New();
    massProps->SetInputData(cleanMesh);
    massProps->Update();
    volMm3 = std::abs(massProps->GetVolume());

    outSnapshot = PartSnapshot{};
    outSnapshot.name = info.completeBaseName();
    outSnapshot.sourceFilePath = info.absoluteFilePath();
    outSnapshot.mesh = cleanMesh;
    outSnapshot.rawBounds = Aabb3{b[0], b[1], b[2], b[3], b[4], b[5]};
    outSnapshot.triangleCount = static_cast<std::uint64_t>(cleanMesh->GetNumberOfPolys());
    outSnapshot.volumeMm3 = volMm3;
    outSnapshot.visible = true;

    // Auto-place cleanly on Z = 0 without overlapping existing parts
    outSnapshot.transform = PartTransform{};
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
    partPtr->mesh = snapshot.mesh;
    partPtr->rawBounds = snapshot.rawBounds;
    partPtr->triangleCount = snapshot.triangleCount;
    partPtr->volumeMm3 = snapshot.volumeMm3;
    partPtr->transform = snapshot.transform;
    partPtr->visible = snapshot.visible;

    const Mat4 M = TransformMath::toWorldMatrix(partPtr->transform, partPtr->rawBounds.center());
    partPtr->worldBounds = computeExactWorldBounds(partPtr->mesh, partPtr->rawBounds, M);

    m_parts[id] = std::move(partPtr);
    m_partOrder.push_back(id);

    recomputeValidation();
    emit partAdded(id);

    if (selectInserted) {
        selectSingle(id);
    }
    return id;
}

bool BuildPlateScene::removePart(PartId id) {
    auto it = m_parts.find(id);
    if (it == m_parts.end()) {
        return false;
    }

    const bool wasSelected = m_selectedIds.remove(id);
    m_selectedOrder.removeAll(id);

    m_partOrder.erase(std::remove(m_partOrder.begin(), m_partOrder.end(), id), m_partOrder.end());
    m_parts.erase(it);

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
    m_selectedIds.clear();
    m_selectedOrder.clear();
    m_partOrder.clear();
    m_parts.clear();
    m_warningPartCount = 0;

    emit selectionChanged(m_selectedOrder);
    emit validationChanged();
    emit sceneCleared();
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
    snap.mesh = p->mesh;
    snap.rawBounds = p->rawBounds;
    snap.triangleCount = p->triangleCount;
    snap.volumeMm3 = p->volumeMm3;
    snap.transform = p->transform;
    snap.visible = p->visible;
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
    p->transform = transform;
    p->transform.rotationQuat = TransformMath::normalizeQuat(p->transform.rotationQuat);

    const Mat4 M = TransformMath::toWorldMatrix(p->transform, p->rawBounds.center());
    p->worldBounds = computeExactWorldBounds(p->mesh, p->rawBounds, M);

    if (autoValidate) {
        recomputeValidation();
    }
    emit partTransformChanged(id);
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
    return true;
}

PartTransform BuildPlateScene::computeDroppedToPlateTransform(PartId id, const PartTransform& candidate) const {
    const ScenePart* p = part(id);
    if (!p) {
        return candidate;
    }
    PartTransform result = candidate;
    result.rotationQuat = TransformMath::normalizeQuat(result.rotationQuat);
    const Mat4 M = TransformMath::toWorldMatrix(result, p->rawBounds.center());
    const Aabb3 wb = computeExactWorldBounds(p->mesh, p->rawBounds, M);
    const double deltaZ = result.zLift - wb.minZ;
    result.translation[2] += deltaZ;
    return result;
}

PartTransform BuildPlateScene::computeCenteredOnPlateTransform(PartId id, const PartTransform& candidate) const {
    const ScenePart* p = part(id);
    if (!p) {
        return candidate;
    }
    PartTransform result = candidate;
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
    // Rotate current orientation so pickedWorldNormal aligns with build plate downward normal (0, 0, -1)
    const Quat alignQuat = TransformMath::shortestArcQuat(pickedWorldNormal, {0.0, 0.0, -1.0});
    PartTransform next = p->transform;
    next.rotationQuat = TransformMath::multiplyQuat(alignQuat, p->transform.rotationQuat);
    return computeDroppedToPlateTransform(id, next);
}

Vec3 BuildPlateScene::computeNonOverlappingSpawnTranslation(const Aabb3& rawBounds, double zLift) const {
    const Vec3 c0 = rawBounds.center();
    const Vec3 sz = rawBounds.size();
    const double baseTz = zLift - rawBounds.minZ;

    // First model lands cleanly centered at (0, 0, zLift)
    if (m_parts.empty()) {
        return {-c0[0], -c0[1], baseTz};
    }

    // Spiral candidate centers outward from origin until no XY overlap (with 5mm clearance)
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

    // Sort largest-footprint first for tighter shelf packing, then center the packed group at (0, 0)
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) {
        return (a.width * a.depth) > (b.width * b.depth);
    });

    const double maxRowWidth = m_plateRadius * 1.414; // inscribed square width inside circle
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

    // 1. Per-part cylindrical build-volume bounds check
    for (PartId id : m_partOrder) {
        ScenePart* p = m_parts[id].get();
        PartValidationFlags flags{};

        if (p->visible) {
            const Aabb3& wb = p->worldBounds;
            flags.belowBuildPlate = (wb.minZ < zEps);
            flags.aboveMaxHeight = (wb.maxZ > m_maxBuildHeight + 1e-3);

            // Check the 4 XY AABB corners (fast & conservative; refine over vertices only if corner exceeds radius)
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

    // 2. Pairwise 3D AABB overlap check across visible parts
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

std::vector<InternalGuiModel> BuildPlateScene::createDllSnapshot(const QString& buildConfigPath,
                                                                 const QString& stylesConfigPath,
                                                                 const QString& stagingDir,
                                                                 QString& outError) const {
    std::vector<InternalGuiModel> snapshot;
    constexpr std::size_t kMaxDllPathLen = 99; // sizeof(GuiData::path) - 1

    const std::string buildCfgStd = QDir::toNativeSeparators(buildConfigPath).toStdString();
    const std::string stylesCfgStd = QDir::toNativeSeparators(stylesConfigPath).toStdString();

    if (buildCfgStd.size() > kMaxDllPathLen || stylesCfgStd.size() > kMaxDllPathLen) {
        outError = QString("Config JSON path exceeds the 99-character DLL buffer limit (%1 chars). "
                           "Please place the config JSON in a shorter directory path.")
                       .arg(std::max(buildCfgStd.size(), stylesCfgStd.size()));
        return {};
    }

    int modelNumber = 1;
    for (PartId id : m_partOrder) {
        const ScenePart* p = part(id);
        if (!p || !p->visible) {
            continue;
        }

        QString effectivePath = QDir::toNativeSeparators(p->sourceFilePath);
        const QString ext = QFileInfo(p->sourceFilePath).suffix().toLower();
        const bool needsStaging = (ext != "stl") ||
                                  (effectivePath.toUtf8().size() > static_cast<qsizetype>(kMaxDllPathLen)) ||
                                  (std::abs(p->transform.scale - 1.0) > 1e-6);

        DllTransformParams dllParams = TransformMath::toDllParams(p->transform, p->rawBounds.center());

        if (needsStaging) {
            QDir dir(stagingDir);
            if (!dir.exists() && !dir.mkpath(".")) {
                outError = QString("Failed to create temporary STL staging folder: %1").arg(stagingDir);
                return {};
            }
            const QString stagedFile = QDir::toNativeSeparators(dir.filePath(QString("part_%1.stl").arg(p->id)));
            if (stagedFile.toUtf8().size() > static_cast<qsizetype>(kMaxDllPathLen)) {
                outError = QString("Staged STL path exceeds 99-character DLL buffer limit: %1").arg(stagedFile);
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
            effectivePath = stagedFile;
        }

        InternalGuiModel entry{};
        entry.path = effectivePath.toStdString();
        entry.buildconfig = buildCfgStd;
        entry.stylesconfig = stylesCfgStd;
        entry.model_number = modelNumber++;
        entry.xpos = dllParams.xpos;
        entry.ypos = dllParams.ypos;
        entry.zpos = dllParams.zpos;
        entry.roll = dllParams.rollRad;
        entry.pitch = dllParams.pitchRad;
        entry.yaw = dllParams.yawRad;

        snapshot.push_back(std::move(entry));
    }

    return snapshot;
}

} // namespace Scene
} // namespace MarcSLM

