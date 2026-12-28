#include "SceneObjectListWidget.hpp"
#include "../theme/ThemeManager.hpp"
#include "../../core/io/MarcMeshIoContract.hpp"

#include "../commands/SceneCommands.hpp"

#include <QFileDialog>
#include <QFileInfo>
#include <QHeaderView>
#include <QMenu>
#include <QMetaObject>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTreeWidget>
#include <QUndoStack>
#include <QVBoxLayout>

namespace MarcSLM {
namespace Presentation {

namespace {
constexpr int kPartIdRole = Qt::UserRole + 1;
}

SceneObjectListWidget::SceneObjectListWidget(Scene::BuildPlateScene* scene,
                                             QUndoStack* undoStack,
                                             QWidget* parent)
    : QWidget(parent)
    , m_scene(scene)
    , m_undoStack(undoStack)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);

    auto* buttons = new QHBoxLayout();
    auto* addButton = new QPushButton(tr("Add Model"), this);
    auto* duplicateButton = new QPushButton(tr("Duplicate"), this);
    auto* deleteButton = new QPushButton(tr("Delete"), this);
    auto* arrangeButton = new QPushButton(tr("Auto-Arrange"), this);
    addButton->setToolTip(tr("Import one or more 3D models (STL, OBJ, AMF, 3MF, POV)"));
    duplicateButton->setShortcut(QKeySequence(QStringLiteral("Ctrl+D")));
    deleteButton->setShortcut(QKeySequence::Delete);
    buttons->addWidget(addButton);
    buttons->addWidget(duplicateButton);
    buttons->addWidget(deleteButton);
    layout->addLayout(buttons);
    layout->addWidget(arrangeButton);

    m_tree = new QTreeWidget(this);
    m_tree->setColumnCount(2);
    m_tree->setHeaderLabels({tr("Build Plate"), tr("Size / Z")});
    m_tree->setRootIsDecorated(false);
    m_tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    m_tree->header()->setStretchLastSection(false);
    m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    layout->addWidget(m_tree, 1);

    connect(addButton, &QPushButton::clicked, this, &SceneObjectListWidget::addFiles);
    connect(duplicateButton, &QPushButton::clicked, this, &SceneObjectListWidget::duplicateSelection);
    connect(deleteButton, &QPushButton::clicked, this, &SceneObjectListWidget::deleteSelection);
    connect(arrangeButton, &QPushButton::clicked, this, &SceneObjectListWidget::autoArrange);
    connect(m_tree, &QTreeWidget::itemSelectionChanged, this, &SceneObjectListWidget::syncSelection);
    connect(m_tree, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem* item, int column) {
        if (m_syncing || column != 0 || !m_scene || !m_undoStack) {
            return;
        }
        const auto id = item->data(0, kPartIdRole).toInt();
        const Scene::ScenePart* part = m_scene->part(id);
        if (!part) {
            return;
        }
        const bool visible = item->checkState(0) == Qt::Checked;
        if (part->visible != visible) {
            m_undoStack->push(new VisibilityCommand(m_scene, id, part->visible, visible));
        }
    });
    connect(m_tree, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint& point) {
        const auto ids = selectedIds();
        if (ids.isEmpty() || !m_scene) {
            return;
        }
        const Scene::PartId primaryId = ids.back();
        const Scene::ScenePart* primaryPart = m_scene->part(primaryId);

        QMenu menu(this);
        QAction* editParams = menu.addAction(
            ids.size() == 1 ? tr("Edit Part Parameters...")
                            : tr("Edit Parameters for %1 Parts...").arg(ids.size()));
        QAction* copyParams = nullptr;
        if (primaryPart && primaryPart->hasCustomConfig()) {
            copyParams = menu.addAction(
                tr("Copy Part Parameters (%1 overrides)").arg(primaryPart->customOverrideCount()));
        }
        QAction* pasteParams = nullptr;
        if (m_hasCopiedOverrides) {
            pasteParams = menu.addAction(
                tr("Paste Part Parameters (%1 overrides)").arg(m_copiedOverrides.size()));
        }
        bool anyCustom = false;
        for (Scene::PartId id : ids) {
            if (const auto* p = m_scene->part(id); p && p->hasCustomConfig()) {
                anyCustom = true;
                break;
            }
        }
        QAction* resetParams = anyCustom ? menu.addAction(tr("Reset Parameters to Global")) : nullptr;

        menu.addSeparator();
        QAction* genSup = menu.addAction(tr("Generate / Update Supports"));
        QAction* toggleSup = nullptr;
        QAction* clearSup = nullptr;
        if (primaryPart && primaryPart->support.mesh != nullptr) {
            toggleSup = menu.addAction(primaryPart->support.visible
                                           ? tr("Hide Part Supports")
                                           : tr("Show Part Supports"));
            clearSup = menu.addAction(tr("Clear Part Supports"));
        }
        QAction* loadSupStl = menu.addAction(tr("Load Support STL..."));
        menu.addSeparator();
        QAction* actExportDlg = nullptr;
        QAction* actExportStl = nullptr;
        QAction* actExportObj = nullptr;
        QAction* actExportAmf = nullptr;
        QAction* actExport3mf = nullptr;
        QAction* actExportPov = nullptr;
        if (ids.size() == 1 && m_exportLoadedEnabled) {
            QMenu* exportMenu = menu.addMenu(tr("Export Model As"));
            actExportDlg = exportMenu->addAction(tr("Configure && Export..."));
            exportMenu->addSeparator();
            actExportStl = exportMenu->addAction(tr("Export as STL (.stl)..."));
            actExportObj = exportMenu->addAction(tr("Export as OBJ (.obj)..."));
            actExportAmf = exportMenu->addAction(tr("Export as AMF (.amf)..."));
            actExport3mf = exportMenu->addAction(tr("Export as 3MF (.3mf)..."));
            actExportPov = exportMenu->addAction(tr("Export as POV (.pov)..."));
            menu.addSeparator();
        }
        QAction* duplicate = menu.addAction(tr("Duplicate"));
        QAction* focus = menu.addAction(tr("Focus Camera"));
        QAction* reset = menu.addAction(tr("Reset Transform"));
        QAction* arrange = menu.addAction(tr("Auto-Arrange All"));
        menu.addSeparator();
        QAction* remove = menu.addAction(tr("Delete"));

        QAction* chosen = menu.exec(m_tree->viewport()->mapToGlobal(point));
        if (!chosen) return;

        if (chosen == editParams) {
            emit editPartParametersRequested(ids);
        } else if (copyParams && chosen == copyParams && primaryPart) {
            m_copiedOverrides = primaryPart->configOverrides;
            m_hasCopiedOverrides = true;
            emit logMessage(tr("-Copied %1 parameter override(s) from '%2'.")
                                .arg(m_copiedOverrides.size())
                                .arg(primaryPart->name));
        } else if (pasteParams && chosen == pasteParams && m_undoStack) {
            std::vector<std::pair<Scene::PartId, Config::BuildConfigOverrides>> before;
            std::vector<std::pair<Scene::PartId, Config::BuildConfigOverrides>> after;
            for (Scene::PartId id : ids) {
                if (const auto* p = m_scene->part(id)) {
                    before.emplace_back(id, p->configOverrides);
                    after.emplace_back(id, m_copiedOverrides);
                }
            }
            if (!after.empty()) {
                m_undoStack->push(new SetPartConfigsCommand(
                    m_scene, std::move(before), std::move(after), tr("Paste Part Parameters")));
            }
        } else if (resetParams && chosen == resetParams && m_undoStack) {
            std::vector<std::pair<Scene::PartId, Config::BuildConfigOverrides>> before;
            std::vector<std::pair<Scene::PartId, Config::BuildConfigOverrides>> after;
            for (Scene::PartId id : ids) {
                if (const auto* p = m_scene->part(id); p && p->hasCustomConfig()) {
                    before.emplace_back(id, p->configOverrides);
                    after.emplace_back(id, Config::BuildConfigOverrides{});
                }
            }
            if (!after.empty()) {
                m_undoStack->push(new SetPartConfigsCommand(
                    m_scene, std::move(before), std::move(after), tr("Reset Part Parameters to Global")));
            }
        } else if (chosen == genSup) {
            emit generateSupportsForPartRequested(primaryId);
        } else if (toggleSup && chosen == toggleSup && primaryPart) {
            m_scene->setPartSupportsVisible(primaryId, !primaryPart->support.visible);
        } else if (clearSup && chosen == clearSup) {
            for (Scene::PartId id : ids) {
                m_scene->clearPartSupports(id);
            }
        } else if (chosen == loadSupStl) {
            const QString startDir = m_scene->activeModelDirectory();
            const QString stl = QFileDialog::getOpenFileName(
                this, tr("Select Support Structure STL"), startDir, tr("STL Files (*.stl)"));
            if (!stl.isEmpty()) {
                emit loadSupportStlForPartRequested(primaryId, stl);
            }
        } else if (actExportDlg && chosen == actExportDlg) {
            emit exportPartRequested(primaryId, static_cast<int>(MARC_MESH_FORMAT_AUTO));
        } else if (actExportStl && chosen == actExportStl) {
            emit exportPartRequested(primaryId, static_cast<int>(MARC_MESH_FORMAT_STL));
        } else if (actExportObj && chosen == actExportObj) {
            emit exportPartRequested(primaryId, static_cast<int>(MARC_MESH_FORMAT_OBJ));
        } else if (actExportAmf && chosen == actExportAmf) {
            emit exportPartRequested(primaryId, static_cast<int>(MARC_MESH_FORMAT_AMF));
        } else if (actExport3mf && chosen == actExport3mf) {
            emit exportPartRequested(primaryId, static_cast<int>(MARC_MESH_FORMAT_3MF));
        } else if (actExportPov && chosen == actExportPov) {
            emit exportPartRequested(primaryId, static_cast<int>(MARC_MESH_FORMAT_POV));
        } else if (chosen == duplicate) {
            duplicateSelection();
        } else if (chosen == focus) {
            emit focusPartRequested(primaryId);
        } else if (chosen == reset) {
            resetSelection();
        } else if (chosen == arrange) {
            autoArrange();
        } else if (chosen == remove) {
            deleteSelection();
        }
    });

    if (m_scene) {
        connect(m_scene, &Scene::BuildPlateScene::partAdded, this, [this](int) { scheduleRebuild(); });
        connect(m_scene, &Scene::BuildPlateScene::partRemoved, this, [this](int) { scheduleRebuild(); });
        connect(m_scene, &Scene::BuildPlateScene::sceneCleared, this, &SceneObjectListWidget::scheduleRebuild);
        connect(m_scene, &Scene::BuildPlateScene::partTransformChanged, this, [this](int) { scheduleRebuild(); });
        connect(m_scene, &Scene::BuildPlateScene::partVisibilityChanged, this, [this](int, bool) { scheduleRebuild(); });
        connect(m_scene, &Scene::BuildPlateScene::partSupportChanged, this, [this](int) { scheduleRebuild(); });
        connect(m_scene, &Scene::BuildPlateScene::partConfigChanged, this, [this](int) { scheduleRebuild(); });
        connect(m_scene, &Scene::BuildPlateScene::globalConfigChanged, this, &SceneObjectListWidget::scheduleRebuild);
        connect(m_scene, &Scene::BuildPlateScene::selectionChanged, this, [this](const QList<int>&) {
            if (!m_syncing) scheduleRebuild();
        });
        connect(m_scene, &Scene::BuildPlateScene::validationChanged, this, &SceneObjectListWidget::scheduleRebuild);
    }

    rebuild();
}

void SceneObjectListWidget::scheduleRebuild() {
    if (m_rebuildScheduled) {
        return;
    }
    m_rebuildScheduled = true;
    // Defer m_tree->clear() to the next event-loop tick so QTreeWidget::itemChanged
    // never destroys an item while Qt is still processing it on the call stack.
    QMetaObject::invokeMethod(this, [this]() {
        m_rebuildScheduled = false;
        rebuild();
    }, Qt::QueuedConnection);
}

QList<Scene::PartId> SceneObjectListWidget::selectedIds() const {
    QList<Scene::PartId> ids;
    for (QTreeWidgetItem* item : m_tree->selectedItems()) {
        ids.push_back(item->data(0, kPartIdRole).toInt());
    }
    return ids;
}

void SceneObjectListWidget::rebuild() {
    if (!m_scene || !m_tree) {
        return;
    }
    m_syncing = true;
    const QSignalBlocker blocker(m_tree);
    m_tree->clear();

    for (const Scene::ScenePart* part : m_scene->allPartsOrdered()) {
        const Scene::Vec3 size = part->worldBounds.size();
        QString label = part->name;
        if (part->validation.hasWarning()) {
            label.prepend(QStringLiteral("! "));
        }
        if (part->inputFormat != MARC_MESH_FORMAT_STL && part->inputFormat != MARC_MESH_FORMAT_AUTO) {
            label.append(QString(" [%1]").arg(QString::fromUtf8(Core::Io::formatShortName(part->inputFormat))));
        }
        if (part->hasCustomConfig()) {
            label.append(QString(" [Cfg:%1]").arg(part->customOverrideCount()));
        }
        switch (part->support.state) {
        case Scene::PartSupportState::Generating:
            label.append(QStringLiteral(" [Sup...]"));
            break;
        case Scene::PartSupportState::Fresh:
            label.append(part->support.visible ? QStringLiteral(" [Sup]")
                                               : QStringLiteral(" [Sup hidden]"));
            break;
        case Scene::PartSupportState::Stale:
            label.append(QStringLiteral(" [Sup: Stale]"));
            break;
        case Scene::PartSupportState::Error:
            label.append(QStringLiteral(" [Sup: Err]"));
            break;
        case Scene::PartSupportState::None:
            break;
        }

        auto* item = new QTreeWidgetItem(m_tree, {
            label,
            QString("%1x%2 | Z=%3")
                .arg(size[0], 0, 'f', 1)
                .arg(size[1], 0, 'f', 1)
                .arg(part->worldBounds.minZ, 0, 'f', 1)
        });
        item->setData(0, kPartIdRole, part->id);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable | Qt::ItemIsSelectable);
        item->setCheckState(0, part->visible ? Qt::Checked : Qt::Unchecked);

        QString tip = QString("Format: %1 | Source: %2")
                          .arg(QString::fromUtf8(Core::Io::formatShortName(part->inputFormat)),
                               part->sourceFilePath);
        if (part->unitScaleOverride > 0.0) {
            tip += QString("\nUnit Scale Override: x%1 -> mm").arg(part->unitScaleOverride, 0, 'g', 5);
        }
        if (part->inputFormat == MARC_MESH_FORMAT_POV) {
            tip += QString("\nPOV Axis: %1").arg(QString::fromUtf8(Core::Io::povAxisModeLabel(part->povAxisMode)));
        }
        if (part->hasCustomConfig()) {
            QStringList keys;
            for (const auto& kv : part->configOverrides) {
                keys << QString::fromStdString(Config::BuildConfigSchema::formatOverrideDisplayLabel(kv.first));
            }
            tip += QString("\nCustom Config (%1 overrides): %2\nOverrides: %3")
                       .arg(part->customOverrideCount())
                       .arg(part->attachedConfigFilePath)
                       .arg(keys.join(", "));
        } else {
            tip += tr("\nParameters: Inherited from Global Configuration");
        }
        item->setToolTip(0, tip);
        const bool dark = ThemeManager::instance().isDark();
        if (part->validation.hasWarning()) {
            item->setForeground(0, QBrush(dark ? QColor(0xF8, 0x71, 0x71) : QColor(0xC0, 0x39, 0x2B)));
            item->setToolTip(1, m_scene->validationSummaryText());
        } else if (part->support.state == Scene::PartSupportState::Stale) {
            item->setForeground(0, QBrush(dark ? QColor(0xFB, 0xBF, 0x24) : QColor(0xB7, 0x79, 0x1F)));
        }
        if (m_scene->isSelected(part->id)) {
            item->setSelected(true);
        }
    }
    m_syncing = false;
}

void SceneObjectListWidget::syncSelection() {
    if (!m_scene || m_syncing) {
        return;
    }
    m_syncing = true;
    m_scene->setSelection(selectedIds());
    m_syncing = false;
}

void SceneObjectListWidget::setOpenDialogFilter(const QString& filter) {
    m_openDialogFilter = filter;
}

void SceneObjectListWidget::setExportLoadedEnabled(bool enabled) {
    m_exportLoadedEnabled = enabled;
}

void SceneObjectListWidget::addFiles() {
    const QString startDir = m_scene ? m_scene->activeModelDirectory() : QString();
    const QString filter = m_openDialogFilter.isEmpty()
                               ? QString::fromStdString(Core::Io::stlOnlyOpenFilter())
                               : m_openDialogFilter;
    const QStringList paths = QFileDialog::getOpenFileNames(
        this, tr("Import 3D Models"), startDir, filter);
    if (!paths.isEmpty()) {
        emit importFilesRequested(paths);
    }
}

void SceneObjectListWidget::duplicateSelection() {
    if (!m_scene || !m_undoStack) {
        return;
    }
    std::vector<Scene::PartSnapshot> copies;
    for (Scene::PartId id : selectedIds()) {
        Scene::PartSnapshot copy = m_scene->snapshotPart(id);
        if (copy.id <= 0) {
            continue;
        }
        const Scene::ScenePart* original = m_scene->part(id);
        const double offset = original ? original->worldBounds.size()[0] + 5.0 : 10.0;
        copy.id = 0;
        copy.name += tr(" copy");
        copy.previewProxyStlPath.clear();
        copy.transform.translation[0] += offset;
        copies.push_back(std::move(copy));
    }
    if (!copies.empty()) {
        m_undoStack->push(new AddPartsCommand(m_scene, std::move(copies)));
    }
}

void SceneObjectListWidget::deleteSelection() {
    const QList<Scene::PartId> ids = selectedIds();
    if (m_scene && m_undoStack && !ids.isEmpty()) {
        m_undoStack->push(new RemovePartsCommand(m_scene, ids));
    }
}

void SceneObjectListWidget::resetSelection() {
    if (!m_scene || !m_undoStack) {
        return;
    }
    std::vector<std::pair<Scene::PartId, Scene::PartTransform>> before;
    std::vector<std::pair<Scene::PartId, Scene::PartTransform>> after;
    for (Scene::PartId id : selectedIds()) {
        if (const Scene::ScenePart* part = m_scene->part(id)) {
            before.emplace_back(id, part->transform);
            Scene::PartTransform reset;
            reset.zLift = 0.0;
            reset.translation = {-part->rawBounds.center()[0],
                                 -part->rawBounds.center()[1],
                                 -part->rawBounds.minZ};
            after.emplace_back(id, reset);
        }
    }
    if (!before.empty()) {
        m_undoStack->push(new TransformPartsCommand(
            m_scene, std::move(before), std::move(after), tr("Reset Transform")));
    }
}

void SceneObjectListWidget::autoArrange() {
    if (!m_scene || !m_undoStack) {
        return;
    }
    const auto after = m_scene->computeAutoArrangeTransforms();
    if (after.empty()) {
        return;
    }
    std::vector<std::pair<Scene::PartId, Scene::PartTransform>> before;
    before.reserve(after.size());
    for (const auto& entry : after) {
        if (const Scene::ScenePart* part = m_scene->part(entry.first)) {
            before.emplace_back(entry.first, part->transform);
        }
    }
    if (!before.empty()) {
        m_undoStack->push(new TransformPartsCommand(
            m_scene, std::move(before), after, tr("Auto-Arrange")));
    }
}

} // namespace Presentation
} // namespace MarcSLM
