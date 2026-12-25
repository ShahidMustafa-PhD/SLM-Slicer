#ifndef MARCSLM_INFRASTRUCTURE_SCENE_BUILDPLATESCENE_HPP
#define MARCSLM_INFRASTRUCTURE_SCENE_BUILDPLATESCENE_HPP

#include "ScenePart.hpp"
#include "../MarcApiService.hpp"
#include "../../core/scene/TransformMath.hpp"
#include "../../marc_qtsrc/slmcommons.h"

#include <QObject>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

#include <memory>
#include <unordered_map>
#include <vector>

namespace MarcSLM {
namespace Scene {

/**
 * @brief Single Source of Truth for all build-plate parts, selection, transforms,
 *        DMLS Z-lift elevation, bounds/collision validation, 3D support preview meshes,
 *        and thread-safe DLL job serialization.
 */
class BuildPlateScene : public QObject {
    Q_OBJECT

public:
    explicit BuildPlateScene(double plateRadiusMm = 100.0,
                             double maxBuildHeightMm = 200.0,
                             QObject* parent = nullptr);
    ~BuildPlateScene() override = default;

    BuildPlateScene(const BuildPlateScene&) = delete;
    BuildPlateScene& operator=(const BuildPlateScene&) = delete;

    // Build volume configuration
    double plateRadius() const noexcept { return m_plateRadius; }
    double maxBuildHeight() const noexcept { return m_maxBuildHeight; }
    void setBuildVolume(double radiusMm, double heightMm);

    // File loading (reads .stl into immutable vtkPolyData, computes exact raw bounds & volume)
    bool loadMeshFile(const QString& filePath, PartSnapshot& outSnapshot, QString& outError) const;

    // Atomic part mutations (used directly and by QUndoCommands)
    PartId insertPartFromSnapshot(const PartSnapshot& snapshot, bool selectInserted = true);
    bool removePart(PartId id);
    void clearAllParts();

    // Queries
    const ScenePart* part(PartId id) const;
    std::vector<const ScenePart*> allPartsOrdered() const;
    int partCount() const noexcept { return static_cast<int>(m_partOrder.size()); }
    int visiblePartCount() const noexcept;
    bool isEmpty() const noexcept { return m_partOrder.empty(); }
    PartSnapshot snapshotPart(PartId id) const;
    PartId allocateNextId() noexcept { return m_nextId++; }

    // Selection management
    QList<PartId> selectedPartIds() const;
    bool isSelected(PartId id) const { return m_selectedIds.contains(id); }
    PartId primarySelectedPartId() const;
    void setSelection(const QList<PartId>& ids);
    void selectSingle(PartId id);
    void toggleSelection(PartId id);
    void selectAll();
    void clearSelection();

    // Combined world AABB center of current selection (used as 3D gizmo pivot)
    bool selectionWorldBounds(Aabb3& outBounds) const;

    // Transform & visibility mutations
    bool setPartTransform(PartId id, const PartTransform& transform, bool autoValidate = true);
    bool setPartsTransforms(const std::vector<std::pair<PartId, PartTransform>>& updates);
    bool setPartVisible(PartId id, bool visible);

    // 3D Support structure state mutations (GUI thread only)
    bool setPartSupportGenerating(PartId id);
    void setAllVisibleSupportsGenerating();
    bool applyPartSupportOutput(const Infrastructure::MarcSupportMeshOutput& output);
    bool setPartSupportError(PartId id, const QString& errorMessage);
    bool attachManualSupportMesh(PartId id,
                                 vtkSmartPointer<vtkPolyData> mesh,
                                 const Aabb3& bounds,
                                 const QString& stlPath,
                                 MarcCoordinateFrame frame = MARC_COORD_BUILD_PLATE_WORLD);
    bool setPartSupportsVisible(PartId id, bool visible);
    bool clearPartSupports(PartId id);
    void clearAllSupports();

    // DMLS placement helpers (compute target PartTransform without mutating, so Undo commands can wrap them)
    PartTransform computeDroppedToPlateTransform(PartId id, const PartTransform& candidate) const;
    PartTransform computeClampedAbovePlateTransform(PartId id,
                                                    const PartTransform& candidate,
                                                    bool syncZLiftFromMinZ = true) const;
    PartTransform computeWorldPositionTransform(PartId id,
                                                const PartTransform& base,
                                                double targetWorldCenterX,
                                                double targetWorldCenterY,
                                                double targetWorldMinZ) const;
    PartTransform computeCenteredOnPlateTransform(PartId id, const PartTransform& candidate) const;
    PartTransform computeLayFlatTransform(PartId id, const Vec3& pickedWorldNormal) const;
    Vec3 computeNonOverlappingSpawnTranslation(const Aabb3& rawBounds, double zLift) const;
    std::vector<std::pair<PartId, PartTransform>> computeAutoArrangeTransforms(double spacingMm = 5.0) const;

    // Exact tight world AABB computed over actual mesh vertices
    static Aabb3 computeExactWorldBounds(vtkPolyData* mesh, const Aabb3& rawBounds, const Mat4& worldMatrix);

    // Validation summary
    int warningPartCount() const noexcept { return m_warningPartCount; }
    QString validationSummaryText() const;

    /**
     * @brief Creates a thread-safe V2/V1 job snapshot for MarcApiService on the GUI thread.
     *
     * Stages binary STLs in `stagingDir` only when required (e.g., V1 <=99-char path limit
     * when `requireShortPathsForV1` is true, or baked uniform scale when V2 scale is unavailable).
     */
    std::vector<Infrastructure::MarcJobModelSpec> createMarcJobSnapshot(
        const QString& buildConfigPath,
        const QString& stylesConfigPath,
        const QString& stagingDir,
        bool requireShortPathsForV1,
        QString& outError) const;

    /**
     * @brief Legacy V1 helper preserved for backward compatibility.
     */
    std::vector<InternalGuiModel> createDllSnapshot(const QString& buildConfigPath,
                                                    const QString& stylesConfigPath,
                                                    const QString& stagingDir,
                                                    QString& outError) const;

signals:
    void partAdded(int partId);
    void partRemoved(int partId);
    void sceneCleared();
    void partTransformChanged(int partId);
    void partVisibilityChanged(int partId, bool visible);
    void partSupportChanged(int partId);
    void selectionChanged(const QList<int>& selectedIds);
    void validationChanged();
    void buildVolumeChanged(double radiusMm, double heightMm);
    void logMessage(const QString& message);

private:
    void recomputeValidation();

    double m_plateRadius = 100.0;
    double m_maxBuildHeight = 200.0;
    PartId m_nextId = 1;

    std::unordered_map<PartId, std::unique_ptr<ScenePart>> m_parts;
    std::vector<PartId> m_partOrder; // Preserves deterministic insertion & slicing order
    QList<PartId> m_selectedOrder;
    QSet<PartId> m_selectedIds;
    int m_warningPartCount = 0;
};

} // namespace Scene
} // namespace MarcSLM

#endif // MARCSLM_INFRASTRUCTURE_SCENE_BUILDPLATESCENE_HPP
