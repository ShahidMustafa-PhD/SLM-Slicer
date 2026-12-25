#include "SceneObjectListWidget.hpp"

#include "../commands/SceneCommands.hpp"

#include <QFileDialog>
#include <QFileInfo>
#include <QHeaderView>
#include <QMenu>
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
    auto* addButton = new QPushButton(tr("Add STL"), this);
    auto* duplicateButton = new QPushButton(tr("Duplicate"), this);
    auto* deleteButton = new QPushButton(tr("Delete"), this);
    auto* arrangeButton = new QPushButton(tr("Auto-Arrange"), this);
    addButton->setToolTip(tr("Import one or more STL models"));
    duplicateButton->setShortcut(QKeySequence(QStringLiteral("Ctrl+D")));
    deleteButton->setShortcut(QKeySequence::Delete);
    buttons->addWidget(addButton);
    buttons->addWidget(duplicateButton);
    buttons->addWidget(deleteButton);
    layout->addLayout(buttons);
    layout->addWidget(arrangeButton);

    m_tree = new QTreeWidget(this);
    m_tree->setColumnCount(2);
    m_tree->setHeaderLabels({tr("Build Plate"), tr("Size (mm)")});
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
        if (ids.isEmpty()) {
            return;
        }
        QMenu menu(this);
        QAction* duplicate = menu.addAction(tr("Duplicate"));
        QAction* focus = menu.addAction(tr("Focus Camera"));
        QAction* reset = menu.addAction(tr("Reset Transform"));
        QAction* arrange = menu.addAction(tr("Auto-Arrange All"));
        menu.addSeparator();
        QAction* remove = menu.addAction(tr("Delete"));
        QAction* chosen = menu.exec(m_tree->viewport()->mapToGlobal(point));
        if (chosen == duplicate) duplicateSelection();
        else if (chosen == focus) emit focusPartRequested(ids.back());
        else if (chosen == reset) resetSelection();
        else if (chosen == arrange) autoArrange();
        else if (chosen == remove) deleteSelection();
    });

    if (m_scene) {
        connect(m_scene, &Scene::BuildPlateScene::partAdded, this, [this](int) { rebuild(); });
        connect(m_scene, &Scene::BuildPlateScene::partRemoved, this, [this](int) { rebuild(); });
        connect(m_scene, &Scene::BuildPlateScene::sceneCleared, this, &SceneObjectListWidget::rebuild);
        connect(m_scene, &Scene::BuildPlateScene::partTransformChanged, this, [this](int) { rebuild(); });
        connect(m_scene, &Scene::BuildPlateScene::partVisibilityChanged, this, [this](int, bool) { rebuild(); });
        connect(m_scene, &Scene::BuildPlateScene::selectionChanged, this, [this](const QList<int>&) {
            if (!m_syncing) rebuild();
        });
        connect(m_scene, &Scene::BuildPlateScene::validationChanged, this, &SceneObjectListWidget::rebuild);
    }

    rebuild();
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
        QString name = part->name;
        if (part->validation.hasWarning()) {
            name.prepend(QStringLiteral("! "));
        }
        auto* item = new QTreeWidgetItem(m_tree, {
            name,
            QString("%1 x %2 x %3")
                .arg(size[0], 0, 'f', 1)
                .arg(size[1], 0, 'f', 1)
                .arg(size[2], 0, 'f', 1)
        });
        item->setData(0, kPartIdRole, part->id);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable | Qt::ItemIsSelectable);
        item->setCheckState(0, part->visible ? Qt::Checked : Qt::Unchecked);
        item->setToolTip(0, part->sourceFilePath);
        if (part->validation.hasWarning()) {
            item->setForeground(0, QBrush(QColor(0xC0, 0x39, 0x2B)));
            item->setToolTip(1, m_scene->validationSummaryText());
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

void SceneObjectListWidget::addFiles() {
    const QStringList paths = QFileDialog::getOpenFileNames(
        this, tr("Import STL Models"), QString(), tr("STL Files (*.stl)"));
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
