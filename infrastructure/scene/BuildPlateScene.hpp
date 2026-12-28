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

    // Active global configuration & STL directory tracking (config files live next to picked STLs)
    const Config::BuildConfig& globalConfig() const noexcept { return m_globalConfig; }
    void setGlobalConfig(const Config::BuildConfig& cfg);

    QString activeModelDirectory() const;
    void setLastModelDirectory(const QString& dirPath);

    // File loading (reads .stl into immutable vtkPolyData, computes exact raw bounds & volume)
    bool loadMeshFile(const QString& filePath, PartSnapshot& outSnapshot, QString& outError) const;

    // Worker-safe STL -> PartSnapshot builder (used by async multi-format proxy & native STL importer)
    static bool buildSnapshotFromStlFile(const QString& canonicalSourcePath,
                                         const QString& stlPathToRead,
                                         MarcMeshFormat inputFormat,
                                         MarcPovAxisMode povAxisMode,
                                         double unitScaleOverride,
                                         const QString& previewProxyPath,
                                         PartSnapshot& outSnapshot,
                                         QString& outError);

    // GUI-thread spawn placement helper for snapshots built on a background worker thread
    void assignNonOverlappingSpawn(PartSnapshot& snapshot);

    // Atomic part mutations (used directly and by QUndoCommands)
    PartId insertPartFromSnapshot(const PartSnapshot& snapshot, bool selectInserted = true);
    bool removePart(PartId id);
    void clearAllParts();
    bool updatePartImportOptionsAndMesh(PartId id,
                                        MarcMeshFormat inputFormat,
                                        MarcPovAxisMode povAxisMode,
                                        double unitScaleOverride,
                                        vtkSmartPointer<vtkPolyData> newMesh,
                                        const Aabb3& newRawBounds,
                                        std::uint64_t triangleCount,
                                        double volumeMm3,
                                        const QString& newPreviewProxyPath = QString());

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

    // Per-part DMLS experimental configuration overrides
    bool setPartConfigOverrides(PartId id, Config::BuildConfigOverrides overrides);
    bool materializePartConfigFile(PartId id, QString& outFilePath, QString& outError);
    void refreshAllPartConfigFiles();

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
     * @brief Creates a thread-safe V2 job snapshot for MarcApiService on the GUI thread.
     *
     * Stages unique binary STLs (`p<id>.stl`) in `stagingDir` whenever duplicated parts share
     * a source filename stem or when a source path exceeds MARC_MAX_PATH_LEN - 1 bytes.
     */
    std::vector<Infrastructure::MarcJobModelSpec> createMarcJobSnapshot(
        const QString& buildConfigPath,
        const QString& stylesConfigPath,
        const QString& stagingDir,
        QString& outError,
        bool useV3UnboundedPaths = false) const;

    bool createSingleModelJobSpec(PartId id,
                                  const QString& globalBuildConfigPath,
                                  Infrastructure::MarcJobModelSpec& outSpec,
                                  QString& outError) const;

signals:
    void partAdded(int partId);
    void partRemoved(int partId);
    void sceneCleared();
    void partTransformChanged(int partId);
    void partVisibilityChanged(int partId, bool visible);
    void partSupportChanged(int partId);
    void partConfigChanged(int partId);
    void globalConfigChanged();
    void selectionChanged(const QList<int>& selectedIds);
    void validationChanged();
    void buildVolumeChanged(double radiusMm, double heightMm);
    void logMessage(const QString& message);
    void proxyFileReleased(const QString& proxyFilePath);

private:
    void recomputeValidation();
    void releaseProxyIfUnreferenced(const QString& proxyPath, PartId ignoringPartId = -1);
    QString computePartConfigPath(const ScenePart& part) const;

    double m_plateRadius = 100.0;
    double m_maxBuildHeight = 200.0;
    PartId m_nextId = 1;

    Config::BuildConfig m_globalConfig{};
    mutable QString m_lastModelDirectory;

    std::unordered_map<PartId, std::unique_ptr<ScenePart>> m_parts;
    std::vector<PartId> m_partOrder; // Preserves deterministic insertion & slicing order
    QList<PartId> m_selectedOrder;
    QSet<PartId> m_selectedIds;
    int m_warningPartCount = 0;
};

} // namespace Scene
} // namespace MarcSLM

#endif // MARCSLM_INFRASTRUCTURE_SCENE_BUILDPLATESCENE_HPP
