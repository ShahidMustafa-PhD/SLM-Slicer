#include "IndustrialRibbonBar.hpp"

#include <QAction>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QMenu>
#include <QSettings>
#include <QSignalBlocker>
#include <QSize>
#include <QSlider>
#include <QStackedWidget>
#include <QTabBar>
#include <QToolButton>
#include <QVBoxLayout>

namespace MarcSLM {
namespace Presentation {

IndustrialRibbonBar::IndustrialRibbonBar(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("industrialRibbon"));
    setAttribute(Qt::WA_StyledBackground, true);
    buildUi();

    QSettings settings(QStringLiteral("ShahidMustafa"), QStringLiteral("MarcSLM"));
    const bool savedCollapsed = settings.value(QStringLiteral("appearance/ribbonCollapsed"), false).toBool();
    setRibbonCollapsed(savedCollapsed, false);
}

QFrame* IndustrialRibbonBar::createGroupCard(const QString& title, QWidget* parent, QLayout*& outContentLayout) {
    auto* card = new QFrame(parent);
    card->setObjectName(QStringLiteral("ribbonGroupCard"));

    auto* outer = new QVBoxLayout(card);
    outer->setContentsMargins(8, 5, 8, 3);
    outer->setSpacing(2);

    auto* contentRow = new QHBoxLayout();
    contentRow->setContentsMargins(0, 0, 0, 0);
    contentRow->setSpacing(5);
    outer->addLayout(contentRow, 1);

    auto* titleLbl = new QLabel(title.toUpper(), card);
    titleLbl->setObjectName(QStringLiteral("ribbonGroupTitle"));
    titleLbl->setAlignment(Qt::AlignCenter);
    outer->addWidget(titleLbl, 0);

    outContentLayout = contentRow;
    return card;
}

QToolButton* IndustrialRibbonBar::createLargeButton(const QString& text,
                                                    const QString& svgResourcePath,
                                                    const QString& tooltip,
                                                    QWidget* parent,
                                                    bool isHeroSlice) {
    auto* btn = new QToolButton(parent);
    btn->setObjectName(isHeroSlice ? QStringLiteral("ribbonHeroSliceBtn")
                                   : QStringLiteral("ribbonLargeBtn"));
    btn->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    btn->setIcon(QIcon(svgResourcePath));
    btn->setIconSize(isHeroSlice ? QSize(30, 30) : QSize(26, 26));
    btn->setText(text);
    btn->setToolTip(tooltip);
    btn->setMinimumSize(isHeroSlice ? 96 : 66, 62);
    btn->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
    return btn;
}

QToolButton* IndustrialRibbonBar::createCompactButton(const QString& text,
                                                      const QString& svgResourcePath,
                                                      const QString& tooltip,
                                                      QWidget* parent) {
    auto* btn = new QToolButton(parent);
    btn->setObjectName(QStringLiteral("ribbonCompactBtn"));
    btn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    if (!svgResourcePath.isEmpty()) {
        btn->setIcon(QIcon(svgResourcePath));
        btn->setIconSize(QSize(16, 16));
    }
    btn->setText(text);
    btn->setToolTip(tooltip);
    btn->setMinimumHeight(27);
    return btn;
}

void IndustrialRibbonBar::buildUi() {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // =========================================================================
    // 1. TOP QUICK ACCESS TOOLBAR + RIBBON TAB STRIP
    // =========================================================================
    auto* qatStrip = new QFrame(this);
    qatStrip->setObjectName(QStringLiteral("qatStrip"));
    auto* qatLayout = new QHBoxLayout(qatStrip);
    qatLayout->setContentsMargins(10, 4, 10, 0);
    qatLayout->setSpacing(6);

    auto* brandBadge = new QLabel(QStringLiteral("MarcSLM"), qatStrip);
    brandBadge->setObjectName(QStringLiteral("brandBadge"));
    qatLayout->addWidget(brandBadge, 0, Qt::AlignVCenter);

    auto makeQatBtn = [&](const QString& text, const QString& iconPath, const QString& tip, bool hero = false) {
        auto* b = new QToolButton(qatStrip);
        b->setObjectName(hero ? QStringLiteral("qatHeroSliceBtn") : QStringLiteral("qatBtn"));
        b->setToolButtonStyle(text.isEmpty() ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);
        if (!iconPath.isEmpty()) {
            b->setIcon(QIcon(iconPath));
            b->setIconSize(QSize(16, 16));
        }
        if (!text.isEmpty()) b->setText(text);
        b->setToolTip(tip);
        b->setFixedHeight(26);
        return b;
    };

    auto* qatAddBtn = makeQatBtn(tr("Add Model"), QStringLiteral(":/ribbon/icons/add_stl.svg"),
                                 tr("Import 3D models (STL, OBJ, AMF, 3MF, POV) onto build plate (Ctrl+O)"));
    connect(qatAddBtn, &QToolButton::clicked, this, &IndustrialRibbonBar::addModelsRequested);
    qatLayout->addWidget(qatAddBtn, 0, Qt::AlignVCenter);

    m_qatUndoBtn = makeQatBtn(QString(), QStringLiteral(":/ribbon/icons/undo.svg"), tr("Undo (Ctrl+Z)"));
    m_qatRedoBtn = makeQatBtn(QString(), QStringLiteral(":/ribbon/icons/redo.svg"), tr("Redo (Ctrl+Y)"));
    qatLayout->addWidget(m_qatUndoBtn, 0, Qt::AlignVCenter);
    qatLayout->addWidget(m_qatRedoBtn, 0, Qt::AlignVCenter);

    auto* qatCfgBtn = makeQatBtn(QString(), QStringLiteral(":/ribbon/icons/settings_global.svg"),
                                 tr("Global DMLS Build & Laser Settings (Ctrl+,)"));
    connect(qatCfgBtn, &QToolButton::clicked, this, [this]() {
        emit openGlobalSettingsRequested(0);
    });
    qatLayout->addWidget(qatCfgBtn, 0, Qt::AlignVCenter);

    m_qatSliceBtn = makeQatBtn(tr("Slice"), QStringLiteral(":/ribbon/icons/slice_hero.svg"),
                               tr("Slice visible parts and export .marc build file (Ctrl+B)"), true);
    connect(m_qatSliceBtn, &QToolButton::clicked, this, &IndustrialRibbonBar::sliceRequested);
    qatLayout->addWidget(m_qatSliceBtn, 0, Qt::AlignVCenter);

    m_qatMachineBtn = makeQatBtn(tr("Machine"), QStringLiteral(":/ribbon/icons/machine_control.svg"),
                                 tr("Launch or switch to MarcSLM Machine Control window (Ctrl+M)"));
    connect(m_qatMachineBtn, &QToolButton::clicked, this, &IndustrialRibbonBar::openMachineControlRequested);
    qatLayout->addWidget(m_qatMachineBtn, 0, Qt::AlignVCenter);

    qatLayout->addSpacing(10);

    // Workflow Ribbon Tabs
    m_tabBar = new QTabBar(qatStrip);
    m_tabBar->setObjectName(QStringLiteral("ribbonTabBar"));
    m_tabBar->setExpanding(false);
    m_tabBar->setDrawBase(false);
    m_tabBar->addTab(tr("File"));
    m_tabBar->addTab(tr("Edit"));
    m_tabBar->addTab(tr("Prepare"));
    m_tabBar->addTab(tr("Supports"));
    m_tabBar->addTab(tr("Slice"));
    m_tabBar->addTab(tr("View"));
    m_tabBar->addTab(tr("Settings"));
    qatLayout->addWidget(m_tabBar, 0, Qt::AlignBottom);

    qatLayout->addStretch(1);

    m_qatThemeBtn = makeQatBtn(tr("Dark"), QStringLiteral(":/ribbon/icons/theme_toggle.svg"),
                               tr("Switch between Midnight Precision Dark and Brushed Silver Light themes"));
    connect(m_qatThemeBtn, &QToolButton::clicked, this, &IndustrialRibbonBar::toggleThemeRequested);
    qatLayout->addWidget(m_qatThemeBtn, 0, Qt::AlignVCenter);

    m_collapseBtn = makeQatBtn(QStringLiteral("▲"), QString(),
                               tr("Collapse or expand the Top Ribbon (double-click any tab)"));
    m_collapseBtn->setFixedWidth(28);
    connect(m_collapseBtn, &QToolButton::clicked, this, [this]() {
        setRibbonCollapsed(!m_collapsed, true);
    });
    qatLayout->addWidget(m_collapseBtn, 0, Qt::AlignVCenter);

    root->addWidget(qatStrip);

    // =========================================================================
    // 2. RIBBON PAGES STACK
    // =========================================================================
    m_tabPages = new QStackedWidget(this);
    m_tabPages->setFixedHeight(92);
    m_tabPages->addWidget(buildFileTab());
    m_tabPages->addWidget(buildEditTab());
    m_tabPages->addWidget(buildPrepareTab());
    m_tabPages->addWidget(buildSupportsTab());
    m_tabPages->addWidget(buildSliceTab());
    m_tabPages->addWidget(buildViewTab());
    m_tabPages->addWidget(buildSettingsTab());
    root->addWidget(m_tabPages);

    connect(m_tabBar, &QTabBar::currentChanged, this, [this](int index) {
        if (m_tabPages && index >= 0 && index < m_tabPages->count()) {
            m_tabPages->setCurrentIndex(index);
            if (m_collapsed) {
                setRibbonCollapsed(false, true);
            }
        }
    });
    connect(m_tabBar, &QTabBar::tabBarDoubleClicked, this, [this](int) {
        setRibbonCollapsed(!m_collapsed, true);
    });

    // Default to Prepare tab on launch so Add STL, Gizmos, and Arrangement are front and center
    m_tabBar->setCurrentIndex(TabPrepare);
    m_tabPages->setCurrentIndex(TabPrepare);
}

QWidget* IndustrialRibbonBar::buildFileTab() {
    auto* page = new QWidget(this);
    auto* row = new QHBoxLayout(page);
    row->setContentsMargins(10, 5, 10, 5);
    row->setSpacing(8);

    // Group 1: Models & Build Plate
    QLayout* modelsLay = nullptr;
    auto* modelsCard = createGroupCard(tr("Models & Plate"), page, modelsLay);
    auto* btnAdd = createLargeButton(tr("Add Model"), QStringLiteral(":/ribbon/icons/add_stl.svg"),
                                     tr("Import one or more 3D models (STL, OBJ, AMF, 3MF, POV) onto the build plate (Ctrl+O)"), modelsCard);
    connect(btnAdd, &QToolButton::clicked, this, &IndustrialRibbonBar::addModelsRequested);
    modelsLay->addWidget(btnAdd);

    auto* btnClearPlate = createLargeButton(tr("Clear Plate"), QStringLiteral(":/ribbon/icons/delete.svg"),
                                            tr("Remove all loaded models from the build plate (Undoable)"), modelsCard);
    connect(btnClearPlate, &QToolButton::clicked, this, &IndustrialRibbonBar::clearBuildPlateRequested);
    modelsLay->addWidget(btnClearPlate);
    m_requireNonEmptyPlate.push_back(btnClearPlate);
    row->addWidget(modelsCard);

    // Group 2: Mesh Interconversion & Export (ABI v2.2)
    QLayout* convLay = nullptr;
    auto* convCard = createGroupCard(tr("Mesh Interconversion"), page, convLay);
    m_btnConvertMesh = createLargeButton(
        tr("Convert\nMesh..."),
        QStringLiteral(":/ribbon/icons/convert_mesh.svg"),
        tr("Convert any disk 3D mesh file across STL, OBJ, AMF, 3MF, and POV-Ray formats"),
        convCard);
    connect(m_btnConvertMesh, &QToolButton::clicked, this, &IndustrialRibbonBar::convertMeshRequested);
    convLay->addWidget(m_btnConvertMesh);

    m_btnExportSelected = createLargeButton(
        tr("Export\nSelected"),
        QStringLiteral(":/ribbon/icons/export_mesh.svg"),
        tr("Export the selected build-plate model to STL, OBJ, AMF, 3MF, or POV-Ray (with optional baked plate transform)"),
        convCard);
    m_btnExportSelected->setPopupMode(QToolButton::MenuButtonPopup);
    connect(m_btnExportSelected, &QToolButton::clicked, this, [this]() {
        emit exportSelectedModelRequested(static_cast<int>(MARC_MESH_FORMAT_AUTO));
    });

    auto* exportMenu = new QMenu(m_btnExportSelected);
    QAction* actExportDlg = exportMenu->addAction(tr("Configure && Export Selected Model..."));
    connect(actExportDlg, &QAction::triggered, this, [this]() {
        emit exportSelectedModelRequested(static_cast<int>(MARC_MESH_FORMAT_AUTO));
    });
    exportMenu->addSeparator();
    auto addQuickExport = [this, exportMenu](const QString& label, MarcMeshFormat fmt) {
        QAction* act = exportMenu->addAction(label);
        connect(act, &QAction::triggered, this, [this, fmt]() {
            emit exportSelectedModelRequested(static_cast<int>(fmt));
        });
    };
    addQuickExport(tr("Export as STL (.stl)..."), MARC_MESH_FORMAT_STL);
    addQuickExport(tr("Export as OBJ (.obj)..."), MARC_MESH_FORMAT_OBJ);
    addQuickExport(tr("Export as AMF (.amf)..."), MARC_MESH_FORMAT_AMF);
    addQuickExport(tr("Export as 3MF (.3mf)..."), MARC_MESH_FORMAT_3MF);
    addQuickExport(tr("Export as POV (.pov)..."), MARC_MESH_FORMAT_POV);
    m_btnExportSelected->setMenu(exportMenu);
    convLay->addWidget(m_btnExportSelected);
    row->addWidget(convCard);

    // Group 2: Unified Configuration
    QLayout* cfgLay = nullptr;
    auto* cfgCard = createGroupCard(tr("Unified JSONC Profile"), page, cfgLay);
    auto* btnLoadCfg = createLargeButton(tr("Load Config"), QStringLiteral(":/ribbon/icons/config_load.svg"),
                                         tr("Load a unified DMLS Build & Laser Styles JSONC file"), cfgCard);
    connect(btnLoadCfg, &QToolButton::clicked, this, &IndustrialRibbonBar::loadConfigJsonRequested);
    cfgLay->addWidget(btnLoadCfg);

    auto* cfgStack = new QVBoxLayout();
    cfgStack->setSpacing(4);
    auto* btnEditCfg = createCompactButton(tr("Global Settings..."), QStringLiteral(":/ribbon/icons/settings_global.svg"),
                                           tr("Open graphical DMLS Build & Laser Settings editor (Ctrl+,)"), cfgCard);
    connect(btnEditCfg, &QToolButton::clicked, this, [this]() { emit openGlobalSettingsRequested(0); });
    cfgStack->addWidget(btnEditCfg);

    auto* btnExit = createCompactButton(tr("Exit MarcSLM"), QStringLiteral(":/ribbon/icons/cancel_stop.svg"),
                                        tr("Close MarcSLM (Alt+F4)"), cfgCard);
    connect(btnExit, &QToolButton::clicked, this, &IndustrialRibbonBar::exitRequested);
    cfgStack->addWidget(btnExit);
    static_cast<QHBoxLayout*>(cfgLay)->addLayout(cfgStack);
    row->addWidget(cfgCard);

    row->addStretch(1);
    return page;
}

QWidget* IndustrialRibbonBar::buildEditTab() {
    auto* page = new QWidget(this);
    auto* row = new QHBoxLayout(page);
    row->setContentsMargins(10, 5, 10, 5);
    row->setSpacing(8);

    // Group 1: History
    QLayout* histLay = nullptr;
    auto* histCard = createGroupCard(tr("History"), page, histLay);
    m_editUndoBtn = createLargeButton(tr("Undo"), QStringLiteral(":/ribbon/icons/undo.svg"),
                                      tr("Undo last build-plate action (Ctrl+Z)"), histCard);
    m_editRedoBtn = createLargeButton(tr("Redo"), QStringLiteral(":/ribbon/icons/redo.svg"),
                                      tr("Redo last undone action (Ctrl+Y)"), histCard);
    histLay->addWidget(m_editUndoBtn);
    histLay->addWidget(m_editRedoBtn);
    row->addWidget(histCard);

    // Group 2: Selection & Lifecycle
    QLayout* selLay = nullptr;
    auto* selCard = createGroupCard(tr("Selection & Parts"), page, selLay);
    auto* btnDup = createLargeButton(tr("Duplicate"), QStringLiteral(":/ribbon/icons/duplicate.svg"),
                                     tr("Duplicate selected part(s) with attached overrides (Ctrl+D)"), selCard);
    connect(btnDup, &QToolButton::clicked, this, &IndustrialRibbonBar::duplicateSelectedRequested);
    selLay->addWidget(btnDup);
    m_requireAnySelection.push_back(btnDup);

    auto* btnDel = createLargeButton(tr("Delete"), QStringLiteral(":/ribbon/icons/delete.svg"),
                                     tr("Delete selected part(s) from the build plate (Del)"), selCard);
    connect(btnDel, &QToolButton::clicked, this, &IndustrialRibbonBar::deleteSelectedRequested);
    selLay->addWidget(btnDel);
    m_requireAnySelection.push_back(btnDel);

    auto* selStack = new QVBoxLayout();
    selStack->setSpacing(4);
    auto* btnSelAll = createCompactButton(tr("Select All"), QStringLiteral(":/ribbon/icons/select_all.svg"),
                                          tr("Select all parts on the build plate (Ctrl+A)"), selCard);
    connect(btnSelAll, &QToolButton::clicked, this, &IndustrialRibbonBar::selectAllRequested);
    selStack->addWidget(btnSelAll);
    m_requireNonEmptyPlate.push_back(btnSelAll);

    auto* btnClearSel = createCompactButton(tr("Deselect"), QStringLiteral(":/ribbon/icons/mode_select.svg"),
                                            tr("Clear current part selection (Esc)"), selCard);
    connect(btnClearSel, &QToolButton::clicked, this, &IndustrialRibbonBar::clearSelectionRequested);
    selStack->addWidget(btnClearSel);
    m_requireAnySelection.push_back(btnClearSel);
    static_cast<QHBoxLayout*>(selLay)->addLayout(selStack);
    row->addWidget(selCard);

    // Group 3: Build Plate Actions
    QLayout* plateLay = nullptr;
    auto* plateCard = createGroupCard(tr("Build Plate Layout"), page, plateLay);
    auto* btnArrange = createLargeButton(tr("Auto-Arrange"), QStringLiteral(":/ribbon/icons/auto_arrange.svg"),
                                         tr("Nest all visible parts cleanly on the build plate"), plateCard);
    connect(btnArrange, &QToolButton::clicked, this, &IndustrialRibbonBar::autoArrangeRequested);
    plateLay->addWidget(btnArrange);
    m_requireNonEmptyPlate.push_back(btnArrange);

    auto* alignStack = new QVBoxLayout();
    alignStack->setSpacing(4);
    auto* btnSeat = createCompactButton(tr("Seat Z=0"), QStringLiteral(":/ribbon/icons/seat_plate.svg"),
                                        tr("Seat selected part directly onto Z = 0.00 mm"), plateCard);
    connect(btnSeat, &QToolButton::clicked, this, &IndustrialRibbonBar::seatOnPlateRequested);
    alignStack->addWidget(btnSeat);
    m_requireSingleSelection.push_back(btnSeat);

    auto* btnCenter = createCompactButton(tr("Center XY"), QStringLiteral(":/ribbon/icons/center_xy.svg"),
                                          tr("Center selected part at plate origin (X=0, Y=0)"), plateCard);
    connect(btnCenter, &QToolButton::clicked, this, &IndustrialRibbonBar::centerOnPlateRequested);
    alignStack->addWidget(btnCenter);
    m_requireSingleSelection.push_back(btnCenter);
    static_cast<QHBoxLayout*>(plateLay)->addLayout(alignStack);
    row->addWidget(plateCard);

    // Group 4: Per-Part Process Experimentation
    QLayout* expLay = nullptr;
    auto* expCard = createGroupCard(tr("Per-Part Setup"), page, expLay);
    auto* btnPartCfg = createLargeButton(tr("Part Params"), QStringLiteral(":/ribbon/icons/part_params.svg"),
                                         tr("Assign custom process & 22-segment laser overrides to selected part(s) (Ctrl+P)"), expCard);
    connect(btnPartCfg, &QToolButton::clicked, this, &IndustrialRibbonBar::editPartParametersRequested);
    expLay->addWidget(btnPartCfg);
    m_requireAnySelection.push_back(btnPartCfg);
    row->addWidget(expCard);

    row->addStretch(1);
    return page;
}

QWidget* IndustrialRibbonBar::buildPrepareTab() {
    auto* page = new QWidget(this);
    auto* row = new QHBoxLayout(page);
    row->setContentsMargins(10, 5, 10, 5);
    row->setSpacing(8);

    // Group 1: Import
    QLayout* impLay = nullptr;
    auto* impCard = createGroupCard(tr("Import"), page, impLay);
    auto* btnAdd = createLargeButton(tr("Add Model"), QStringLiteral(":/ribbon/icons/add_stl.svg"),
                                     tr("Import 3D models (STL, OBJ, AMF, 3MF, POV) onto the build plate (Ctrl+O)"), impCard);
    connect(btnAdd, &QToolButton::clicked, this, &IndustrialRibbonBar::addModelsRequested);
    impLay->addWidget(btnAdd);
    row->addWidget(impCard);

    // Group 2: 3D Transform Gizmos (Checkable exclusive mode buttons)
    QLayout* gizLay = nullptr;
    auto* gizCard = createGroupCard(tr("Orientation & Gizmo Tools"), page, gizLay);
    m_gizmoButtonGroup = new QButtonGroup(this);
    m_gizmoButtonGroup->setExclusive(true);

    auto addGizmoBtn = [&](const QString& label, const QString& icon, const QString& tip,
                           Infrastructure::GizmoMode mode) {
        auto* b = createLargeButton(label, icon, tip, gizCard);
        b->setCheckable(true);
        m_gizmoButtonGroup->addButton(b, static_cast<int>(mode));
        gizLay->addWidget(b);
        connect(b, &QToolButton::clicked, this, [this, mode]() {
            emit gizmoModeSelected(mode);
        });
        return b;
    };
    auto* selBtn = addGizmoBtn(tr("Select (Q)"), QStringLiteral(":/ribbon/icons/mode_select.svg"),
                               tr("Select parts on the build plate (Shortcut: Q)"), Infrastructure::GizmoMode::Select);
    selBtn->setChecked(true);
    addGizmoBtn(tr("Move (T)"), QStringLiteral(":/ribbon/icons/mode_move.svg"),
                tr("Translate selected part(s) in X, Y, Z (Shortcut: T)"), Infrastructure::GizmoMode::Translate);
    addGizmoBtn(tr("Rotate (R)"), QStringLiteral(":/ribbon/icons/mode_rotate.svg"),
                tr("Rotate selected part(s) around Roll, Pitch, Yaw (Shortcut: R)"), Infrastructure::GizmoMode::Rotate);
    addGizmoBtn(tr("Lay Flat (F)"), QStringLiteral(":/ribbon/icons/mode_layflat.svg"),
                tr("Click any face on a part to seat that face flat onto the build plate (Shortcut: F)"),
                Infrastructure::GizmoMode::LayFlat);
    row->addWidget(gizCard);

    // Group 3: Build Plate Positioning
    QLayout* alignLay = nullptr;
    auto* alignCard = createGroupCard(tr("Alignment & Nesting"), page, alignLay);
    auto* btnArrange = createLargeButton(tr("Auto-Arrange"), QStringLiteral(":/ribbon/icons/auto_arrange.svg"),
                                         tr("Automatically nest all visible parts on the circular build plate"), alignCard);
    connect(btnArrange, &QToolButton::clicked, this, &IndustrialRibbonBar::autoArrangeRequested);
    alignLay->addWidget(btnArrange);
    m_requireNonEmptyPlate.push_back(btnArrange);

    auto* snapGrid = new QGridLayout();
    snapGrid->setHorizontalSpacing(4);
    snapGrid->setVerticalSpacing(4);

    auto* btnSeat = createCompactButton(tr("Seat Z=0"), QStringLiteral(":/ribbon/icons/seat_plate.svg"),
                                        tr("Drop selected part onto build plate Z = 0.00 mm"), alignCard);
    connect(btnSeat, &QToolButton::clicked, this, &IndustrialRibbonBar::seatOnPlateRequested);
    snapGrid->addWidget(btnSeat, 0, 0);
    m_requireSingleSelection.push_back(btnSeat);

    auto* btnCenter = createCompactButton(tr("Center XY"), QStringLiteral(":/ribbon/icons/center_xy.svg"),
                                          tr("Center selected part at (X=0, Y=0) preserving Z lift"), alignCard);
    connect(btnCenter, &QToolButton::clicked, this, &IndustrialRibbonBar::centerOnPlateRequested);
    snapGrid->addWidget(btnCenter, 0, 1);
    m_requireSingleSelection.push_back(btnCenter);

    auto* btnResetRot = createCompactButton(tr("Reset Rot"), QStringLiteral(":/ribbon/icons/mode_rotate.svg"),
                                            tr("Reset orientation to (0, 0, 0) preserving Z lift"), alignCard);
    connect(btnResetRot, &QToolButton::clicked, this, &IndustrialRibbonBar::resetRotationRequested);
    snapGrid->addWidget(btnResetRot, 1, 0, 1, 2);
    m_requireSingleSelection.push_back(btnResetRot);

    static_cast<QHBoxLayout*>(alignLay)->addLayout(snapGrid);
    row->addWidget(alignCard);

    // Group 4: DLL Coordinate Ownership Mode
    QLayout* modeLay = nullptr;
    auto* modeCard = createGroupCard(tr("DLL Coordinate Mode"), page, modeLay);
    auto* modeCol = new QVBoxLayout();
    modeCol->setSpacing(4);
    auto* modeHint = new QLabel(tr("Build-Plate XYZ Authority:"), modeCard);
    modeHint->setObjectName(QStringLiteral("mutedLabel"));
    modeCol->addWidget(modeHint);

    m_placementCombo = new QComboBox(modeCard);
    m_placementCombo->setMinimumWidth(195);
    m_placementCombo->addItem(tr("GUI Explicit XYZ (Exact)"), static_cast<int>(MARC_PLACEMENT_GUI_EXPLICIT_XYZ));
    m_placementCombo->addItem(tr("DLL Auto-Arrange"), static_cast<int>(MARC_PLACEMENT_AUTO_ARRANGE));
    m_placementCombo->setToolTip(
        tr("GUI Explicit XYZ passes exact user-chosen build-plate (X, Y, Z) coordinates directly to the V2 slicer DLL."));
    connect(m_placementCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
        const auto m = (idx == 0) ? MARC_PLACEMENT_GUI_EXPLICIT_XYZ : MARC_PLACEMENT_AUTO_ARRANGE;
        emit placementModeChanged(m);
    });
    modeCol->addWidget(m_placementCombo);
    static_cast<QHBoxLayout*>(modeLay)->addLayout(modeCol);
    row->addWidget(modeCard);

    row->addStretch(1);
    return page;
}

QWidget* IndustrialRibbonBar::buildSupportsTab() {
    auto* page = new QWidget(this);
    auto* row = new QHBoxLayout(page);
    row->setContentsMargins(10, 5, 10, 5);
    row->setSpacing(8);

    // Group 1: Support Generation
    QLayout* genLay = nullptr;
    auto* genCard = createGroupCard(tr("3D Support Preview"), page, genLay);
    m_btnGenerateSupports = createLargeButton(tr("Generate\nSupports"), QStringLiteral(":/ribbon/icons/supports_generate.svg"),
                                              tr("Generate / update 3D support structures on the build plate (Ctrl+G)"), genCard);
    connect(m_btnGenerateSupports, &QToolButton::clicked, this, &IndustrialRibbonBar::generateSupportsRequested);
    genLay->addWidget(m_btnGenerateSupports);

    auto* supStack = new QVBoxLayout();
    supStack->setSpacing(5);
    m_chkAutoSupports = new QCheckBox(tr("Auto-Update on Move/Rotate"), genCard);
    m_chkAutoSupports->setToolTip(tr("Automatically regenerate 3D support preview (debounced) when parts move or rotate"));
    connect(m_chkAutoSupports, &QCheckBox::toggled, this, &IndustrialRibbonBar::autoUpdateSupportsToggled);
    supStack->addWidget(m_chkAutoSupports);

    m_btnClearSupports = createCompactButton(tr("Clear All 3D Supports"), QStringLiteral(":/ribbon/icons/delete.svg"),
                                             tr("Remove all generated 3D support actors from the viewport"), genCard);
    connect(m_btnClearSupports, &QToolButton::clicked, this, &IndustrialRibbonBar::clearAllSupportsRequested);
    supStack->addWidget(m_btnClearSupports);
    static_cast<QHBoxLayout*>(genLay)->addLayout(supStack);
    row->addWidget(genCard);

    // Group 2: Support Viewport Appearance
    QLayout* visLay = nullptr;
    auto* visCard = createGroupCard(tr("Support Material Appearance"), page, visLay);
    m_btnSupportsVis = createLargeButton(tr("Supports:\nVisible"), QStringLiteral(":/ribbon/icons/supports_toggle.svg"),
                                         tr("Show or hide all 3D support meshes in the build-plate viewport"), visCard);
    m_btnSupportsVis->setCheckable(true);
    m_btnSupportsVis->setChecked(true);
    connect(m_btnSupportsVis, &QToolButton::toggled, this, [this](bool checked) {
        m_btnSupportsVis->setText(checked ? tr("Supports:\nVisible") : tr("Supports:\nHidden"));
        emit supportsVisibilityToggled(checked);
    });
    visLay->addWidget(m_btnSupportsVis);

    auto* styleGrid = new QGridLayout();
    styleGrid->setHorizontalSpacing(6);
    styleGrid->setVerticalSpacing(5);

    styleGrid->addWidget(new QLabel(tr("Shading:"), visCard), 0, 0);
    m_cmbSupportStyle = new QComboBox(visCard);
    m_cmbSupportStyle->setMinimumWidth(118);
    m_cmbSupportStyle->addItem(tr("Translucent"));
    m_cmbSupportStyle->addItem(tr("Solid Metallic"));
    m_cmbSupportStyle->addItem(tr("Wireframe"));
    connect(m_cmbSupportStyle, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
        using Style = Infrastructure::SupportDisplayStyle;
        const Style st = (idx == 1) ? Style::Solid : (idx == 2) ? Style::Wireframe : Style::Translucent;
        if (m_sldSupportOpacity) m_sldSupportOpacity->setEnabled(st == Style::Translucent);
        emit supportDisplayStyleChanged(st);
    });
    styleGrid->addWidget(m_cmbSupportStyle, 0, 1);

    styleGrid->addWidget(new QLabel(tr("Opacity:"), visCard), 1, 0);
    m_sldSupportOpacity = new QSlider(Qt::Horizontal, visCard);
    m_sldSupportOpacity->setRange(15, 100);
    m_sldSupportOpacity->setValue(72);
    m_sldSupportOpacity->setFixedWidth(118);
    m_sldSupportOpacity->setToolTip(tr("3D support mesh opacity (15% - 100%)"));
    connect(m_sldSupportOpacity, &QSlider::valueChanged, this, [this](int val) {
        emit supportOpacityChanged(static_cast<double>(val) / 100.0);
    });
    styleGrid->addWidget(m_sldSupportOpacity, 1, 1);

    static_cast<QHBoxLayout*>(visLay)->addLayout(styleGrid);
    row->addWidget(visCard);

    // Group 3: Support Architecture Settings Shortcut
    QLayout* cfgLay = nullptr;
    auto* cfgCard = createGroupCard(tr("Support Parameters"), page, cfgLay);
    auto* btnSupCfg = createLargeButton(tr("3D Support\nSettings"), QStringLiteral(":/ribbon/icons/settings_global.svg"),
                                        tr("Open Global DMLS Settings directly on the '3D Supports' tab"), cfgCard);
    connect(btnSupCfg, &QToolButton::clicked, this, [this]() {
        emit openGlobalSettingsRequested(4); // Tab 4 = 3D Supports (after Laser Scan Styles at index 2)
    });
    cfgLay->addWidget(btnSupCfg);
    row->addWidget(cfgCard);

    row->addStretch(1);
    return page;
}

QWidget* IndustrialRibbonBar::buildSliceTab() {
    auto* page = new QWidget(this);
    auto* row = new QHBoxLayout(page);
    row->setContentsMargins(10, 5, 10, 5);
    row->setSpacing(8);

    // Group 1: Hero Slice & Export CTA
    QLayout* sliceLay = nullptr;
    auto* sliceCard = createGroupCard(tr("DMLS Build Generation"), page, sliceLay);
    m_btnHeroSlice = createLargeButton(tr("SLICE &&\nEXPORT"), QStringLiteral(":/ribbon/icons/slice_hero.svg"),
                                       tr("Execute DMLS slicing, hatching, and .marc build export via V2 DLL (Ctrl+B)"),
                                       sliceCard, true);
    connect(m_btnHeroSlice, &QToolButton::clicked, this, &IndustrialRibbonBar::sliceRequested);
    sliceLay->addWidget(m_btnHeroSlice);

    m_btnCancelJob = createLargeButton(tr("Cancel\nJob"), QStringLiteral(":/ribbon/icons/cancel_stop.svg"),
                                       tr("Cancel in-flight slicing or support preview operation"), sliceCard);
    m_btnCancelJob->setEnabled(false);
    connect(m_btnCancelJob, &QToolButton::clicked, this, &IndustrialRibbonBar::cancelJobRequested);
    sliceLay->addWidget(m_btnCancelJob);
    row->addWidget(sliceCard);

    // Group 2: Scan-Vector & Output Inspection
    QLayout* inspLay = nullptr;
    auto* inspCard = createGroupCard(tr("Scan-Vector Inspection"), page, inspLay);
    auto* btnLayers = createLargeButton(tr("Layer\nPreview"), QStringLiteral(":/ribbon/icons/layer_preview.svg"),
                                        tr("Inspect high-zoom 2D SVG scan vectors, 2D-to-3D wireframe & build animation (Ctrl+L)"),
                                        inspCard);
    connect(btnLayers, &QToolButton::clicked, this, &IndustrialRibbonBar::layerPreviewRequested);
    inspLay->addWidget(btnLayers);

    auto* outStack = new QVBoxLayout();
    outStack->setSpacing(4);
    auto* btnOpenOut = createCompactButton(tr("Open OutPut Folder"), QStringLiteral(":/ribbon/icons/open_folder.svg"),
                                           tr("Open the slicer OutPut directory (.marc, STLs, SVG layers) in File Explorer"),
                                           inspCard);
    connect(btnOpenOut, &QToolButton::clicked, this, &IndustrialRibbonBar::openOutputFolderRequested);
    outStack->addWidget(btnOpenOut);

    auto* btnLaserCfg = createCompactButton(tr("Laser Scan Styles..."), QStringLiteral(":/ribbon/icons/laser_styles.svg"),
                                            tr("Review or edit the 22 thermal-segment laser power & galvo speeds before slicing"),
                                            inspCard);
    connect(btnLaserCfg, &QToolButton::clicked, this, [this]() {
        emit openGlobalSettingsRequested(2); // Tab 2 = Laser Scan Styles (22)
    });
    outStack->addWidget(btnLaserCfg);
    static_cast<QHBoxLayout*>(inspLay)->addLayout(outStack);
    row->addWidget(inspCard);

    // Group 3: Integrated Machine Control Suite (Out-of-Process Host + Live Slice Handoff)
    QLayout* machLay = nullptr;
    auto* machCard = createGroupCard(tr("DMLS Machine Control"), page, machLay);
    m_btnOpenMachine = createLargeButton(
        tr("Machine\nControl"),
        QStringLiteral(":/ribbon/icons/machine_control.svg"),
        tr("Launch or switch immediately to the MarcSLM Machine Control interface (Ctrl+M)"),
        machCard);
    connect(m_btnOpenMachine, &QToolButton::clicked, this, &IndustrialRibbonBar::openMachineControlRequested);
    machLay->addWidget(m_btnOpenMachine);

    auto* machCol = new QVBoxLayout();
    machCol->setSpacing(4);

    m_machineProfileCombo = new QComboBox(machCard);
    m_machineProfileCombo->setMinimumWidth(240);
    m_machineProfileCombo->setToolTip(tr("Select target DMLS printer / virtual twin profile"));
    connect(m_machineProfileCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &IndustrialRibbonBar::machineProfileChanged);
    machCol->addWidget(m_machineProfileCombo);

    auto* machActionRow = new QHBoxLayout();
    machActionRow->setContentsMargins(0, 0, 0, 0);
    machActionRow->setSpacing(6);

    m_btnSendSlice = createCompactButton(
        tr("Send Slice to Machine"),
        QStringLiteral(":/ribbon/icons/export_mesh.svg"),
        tr("Open Machine Control and load the latest generated .marc slice & config automatically (Ctrl+Shift+M)"),
        machCard);
    m_btnSendSlice->setEnabled(false);
    connect(m_btnSendSlice, &QToolButton::clicked, this, &IndustrialRibbonBar::sendSliceToMachineRequested);
    machActionRow->addWidget(m_btnSendSlice);

    m_machineStateBadge = new QLabel(tr("Stopped"), machCard);
    m_machineStateBadge->setObjectName(QStringLiteral("mutedLabel"));
    machActionRow->addWidget(m_machineStateBadge);

    machCol->addLayout(machActionRow);
    static_cast<QHBoxLayout*>(machLay)->addLayout(machCol);
    row->addWidget(machCard);

    row->addStretch(1);
    return page;
}

QWidget* IndustrialRibbonBar::buildViewTab() {
    auto* page = new QWidget(this);
    auto* row = new QHBoxLayout(page);
    row->setContentsMargins(10, 5, 10, 5);
    row->setSpacing(8);

    // Group 1: Camera Framing & Presets
    QLayout* camLay = nullptr;
    auto* camCard = createGroupCard(tr("3D Camera Views"), page, camLay);
    auto* btnFit = createLargeButton(tr("Fit All"), QStringLiteral(":/ribbon/icons/cam_fit.svg"),
                                     tr("Frame entire build plate in 3D viewport (Space)"), camCard);
    connect(btnFit, &QToolButton::clicked, this, &IndustrialRibbonBar::fitAllRequested);
    camLay->addWidget(btnFit);

    auto* btnFocus = createLargeButton(tr("Focus\nPart"), QStringLiteral(":/ribbon/icons/center_xy.svg"),
                                       tr("Zoom camera onto the selected part (Shortcut: Z)"), camCard);
    connect(btnFocus, &QToolButton::clicked, this, &IndustrialRibbonBar::focusSelectedRequested);
    camLay->addWidget(btnFocus);
    m_requireAnySelection.push_back(btnFocus);

    auto* presetGrid = new QGridLayout();
    presetGrid->setHorizontalSpacing(4);
    presetGrid->setVerticalSpacing(4);
    auto addCam = [&](int r, int c, const QString& label, const QString& tip,
                      Infrastructure::BuildPlateViewport::CameraPreset preset) {
        auto* b = createCompactButton(label, QStringLiteral(":/ribbon/icons/cam_iso.svg"), tip, camCard);
        connect(b, &QToolButton::clicked, this, [this, preset]() {
            emit cameraPresetRequested(preset);
        });
        presetGrid->addWidget(b, r, c);
    };
    using Preset = Infrastructure::BuildPlateViewport::CameraPreset;
    addCam(0, 0, tr("Iso (0)"),   tr("Isometric View (0)"), Preset::Isometric);
    addCam(0, 1, tr("Top (1)"),   tr("Top View (1)"),       Preset::Top);
    addCam(0, 2, tr("Front (2)"), tr("Front View (2)"),     Preset::Front);
    addCam(1, 0, tr("Back (3)"),  tr("Back View (3)"),      Preset::Back);
    addCam(1, 1, tr("Left (4)"),  tr("Left View (4)"),      Preset::Left);
    addCam(1, 2, tr("Right (5)"), tr("Right View (5)"),     Preset::Right);
    static_cast<QHBoxLayout*>(camLay)->addLayout(presetGrid);
    row->addWidget(camCard);

    // Group 2: Dockable Panels
    QLayout* dockLay = nullptr;
    auto* dockCard = createGroupCard(tr("Workspace Panels"), page, dockLay);
    auto* dockGrid = new QGridLayout();
    dockGrid->setHorizontalSpacing(4);
    dockGrid->setVerticalSpacing(4);

    m_btnDockModels = createCompactButton(tr("Models List"), QStringLiteral(":/ribbon/icons/panel_dock.svg"),
                                          tr("Show or hide the Build Plate Models dock"), dockCard);
    m_btnDockModels->setCheckable(true);
    dockGrid->addWidget(m_btnDockModels, 0, 0);

    m_btnDockInspector = createCompactButton(tr("XYZ Inspector"), QStringLiteral(":/ribbon/icons/panel_dock.svg"),
                                             tr("Show or hide the XYZ & Orientation Inspector dock"), dockCard);
    m_btnDockInspector->setCheckable(true);
    dockGrid->addWidget(m_btnDockInspector, 0, 1);

    m_btnDockLog = createCompactButton(tr("Operation Log"), QStringLiteral(":/ribbon/icons/panel_dock.svg"),
                                       tr("Show or hide the bottom Operation Log console dock"), dockCard);
    m_btnDockLog->setCheckable(true);
    dockGrid->addWidget(m_btnDockLog, 1, 0);

    auto* btnClearLog = createCompactButton(tr("Clear Log"), QStringLiteral(":/ribbon/icons/delete.svg"),
                                            tr("Clear messages in the Operation Log console"), dockCard);
    connect(btnClearLog, &QToolButton::clicked, this, &IndustrialRibbonBar::clearLogRequested);
    dockGrid->addWidget(btnClearLog, 1, 1);

    static_cast<QHBoxLayout*>(dockLay)->addLayout(dockGrid);
    row->addWidget(dockCard);

    // Group 3: Glossy UI Theme
    QLayout* thmLay = nullptr;
    auto* thmCard = createGroupCard(tr("Appearance"), page, thmLay);
    m_btnViewTheme = createLargeButton(tr("Midnight\nDark"), QStringLiteral(":/ribbon/icons/theme_toggle.svg"),
                                       tr("Toggle between Midnight Precision Dark and Brushed Silver Light themes"), thmCard);
    connect(m_btnViewTheme, &QToolButton::clicked, this, &IndustrialRibbonBar::toggleThemeRequested);
    thmLay->addWidget(m_btnViewTheme);
    row->addWidget(thmCard);

    row->addStretch(1);
    return page;
}

QWidget* IndustrialRibbonBar::buildSettingsTab() {
    auto* page = new QWidget(this);
    auto* row = new QHBoxLayout(page);
    row->setContentsMargins(10, 5, 10, 5);
    row->setSpacing(8);

    // Group 1: Global Process & 22 Laser Scan Styles
    QLayout* glbLay = nullptr;
    auto* glbCard = createGroupCard(tr("Master DMLS & Laser Configuration"), page, glbLay);
    auto* btnGlobal = createLargeButton(tr("Global\nSettings"), QStringLiteral(":/ribbon/icons/settings_global.svg"),
                                        tr("Open full graphical DMLS Build Settings editor (Ctrl+,)"), glbCard);
    connect(btnGlobal, &QToolButton::clicked, this, [this]() {
        emit openGlobalSettingsRequested(0);
    });
    glbLay->addWidget(btnGlobal);

    auto* btnLaser = createLargeButton(tr("Laser Scan\nStyles (22)"), QStringLiteral(":/ribbon/icons/laser_styles.svg"),
                                       tr("Configure laser power, speed, focus, VED & SCANLAB RTC galvo delays across all 22 scan segments"),
                                       glbCard);
    connect(btnLaser, &QToolButton::clicked, this, [this]() {
        emit openGlobalSettingsRequested(2);
    });
    glbLay->addWidget(btnLaser);

    auto* btnScanPat = createLargeButton(tr("Scan\nPatterns"), QStringLiteral(":/ribbon/icons/auto_arrange.svg"),
                                         tr("Configure checkerboard islands, stripe widths, 67° layer rotation & gas-flow order"),
                                         glbCard);
    connect(btnScanPat, &QToolButton::clicked, this, [this]() {
        emit openGlobalSettingsRequested(1);
    });
    glbLay->addWidget(btnScanPat);
    row->addWidget(glbCard);

    // Group 2: Per-Part Overrides & Profiles
    QLayout* partLay = nullptr;
    auto* partCard = createGroupCard(tr("Experimentation & Profiles"), page, partLay);
    auto* btnPart = createLargeButton(tr("Per-Part\nParameters"), QStringLiteral(":/ribbon/icons/part_params.svg"),
                                      tr("Attach custom process & laser overrides to selected part(s) (Ctrl+P)"), partCard);
    connect(btnPart, &QToolButton::clicked, this, &IndustrialRibbonBar::editPartParametersRequested);
    partLay->addWidget(btnPart);
    m_requireAnySelection.push_back(btnPart);

    auto* btnLoad = createLargeButton(tr("Load\nJSONC..."), QStringLiteral(":/ribbon/icons/config_load.svg"),
                                      tr("Load an existing unified marc_build_config.json profile from disk"), partCard);
    connect(btnLoad, &QToolButton::clicked, this, &IndustrialRibbonBar::loadConfigJsonRequested);
    partLay->addWidget(btnLoad);
    row->addWidget(partCard);

    row->addStretch(1);
    return page;
}

void IndustrialRibbonBar::bindUndoRedoActions(QAction* undoAction, QAction* redoAction) {
    auto bindToolToAction = [this](QToolButton* btn, QAction* act, const QString& iconPath, const QString& fallbackLabel) {
        if (!btn || !act) return;
        btn->setEnabled(act->isEnabled());
        btn->setToolTip(act->text() + QStringLiteral(" (") + act->shortcut().toString() + QStringLiteral(")"));
        connect(btn, &QToolButton::clicked, act, &QAction::trigger);
        connect(act, &QAction::changed, this, [btn, act, iconPath, fallbackLabel]() {
            btn->setEnabled(act->isEnabled());
            btn->setIcon(QIcon(iconPath));
            if (btn->toolButtonStyle() == Qt::ToolButtonTextUnderIcon) {
                btn->setText(fallbackLabel);
            }
            btn->setToolTip(act->text() + QStringLiteral(" (") + act->shortcut().toString() + QStringLiteral(")"));
        });
    };
    bindToolToAction(m_qatUndoBtn, undoAction, QStringLiteral(":/ribbon/icons/undo.svg"), tr("Undo"));
    bindToolToAction(m_editUndoBtn, undoAction, QStringLiteral(":/ribbon/icons/undo.svg"), tr("Undo"));
    bindToolToAction(m_qatRedoBtn, redoAction, QStringLiteral(":/ribbon/icons/redo.svg"), tr("Redo"));
    bindToolToAction(m_editRedoBtn, redoAction, QStringLiteral(":/ribbon/icons/redo.svg"), tr("Redo"));
}

void IndustrialRibbonBar::bindDockViewActions(QAction* modelsDockAction,
                                              QAction* inspectorDockAction,
                                              QAction* logDockAction) {
    auto bindDockBtn = [this](QToolButton* btn, QAction* act) {
        if (!btn || !act) return;
        btn->setChecked(act->isChecked());
        connect(btn, &QToolButton::clicked, act, &QAction::trigger);
        connect(act, &QAction::toggled, btn, &QToolButton::setChecked);
    };
    bindDockBtn(m_btnDockModels, modelsDockAction);
    bindDockBtn(m_btnDockInspector, inspectorDockAction);
    bindDockBtn(m_btnDockLog, logDockAction);
}

void IndustrialRibbonBar::updateSceneContext(int totalPartCount, int selectedPartCount, bool anySupportsExist) {
    m_cachedSelectedCount = selectedPartCount;
    const bool hasParts = (totalPartCount > 0);
    const bool hasSel   = (selectedPartCount > 0);
    const bool oneSel   = (selectedPartCount == 1);

    for (QWidget* w : m_requireNonEmptyPlate) {
        if (w) w->setEnabled(hasParts);
    }
    for (QWidget* w : m_requireAnySelection) {
        if (w) w->setEnabled(hasSel);
    }
    for (QWidget* w : m_requireSingleSelection) {
        if (w) w->setEnabled(oneSel);
    }
    if (m_btnClearSupports) {
        m_btnClearSupports->setEnabled(anySupportsExist);
    }
    refreshInterconversionEnablement();
}

void IndustrialRibbonBar::updateJobBusyState(bool slicingBusy, bool supportPreviewBusy) {
    const bool anyBusy = slicingBusy || supportPreviewBusy;
    m_cachedAnyJobBusy = anyBusy;
    if (m_btnHeroSlice) m_btnHeroSlice->setEnabled(!slicingBusy);
    if (m_qatSliceBtn)  m_qatSliceBtn->setEnabled(!slicingBusy);
    if (m_btnGenerateSupports) m_btnGenerateSupports->setEnabled(!anyBusy);
    if (m_btnCancelJob) m_btnCancelJob->setEnabled(anyBusy);
    refreshInterconversionEnablement();
}

void IndustrialRibbonBar::updateV22InterconversionState(bool canConvertFile,
                                                        bool canExportLoaded,
                                                        const QString& unavailableReason) {
    m_v22CanConvert = canConvertFile;
    m_v22CanExport = canExportLoaded;
    m_v22UnavailableReason = unavailableReason;
    refreshInterconversionEnablement();
}

void IndustrialRibbonBar::refreshInterconversionEnablement() {
    const QString fallbackTip = m_v22UnavailableReason.isEmpty()
                                    ? tr("Requires libmarcapi.dll ABI v2.2+")
                                    : m_v22UnavailableReason;
    if (m_btnConvertMesh) {
        m_btnConvertMesh->setEnabled(m_v22CanConvert && !m_cachedAnyJobBusy);
        m_btnConvertMesh->setToolTip(
            m_v22CanConvert
                ? tr("Convert any disk 3D mesh file across STL, OBJ, AMF, 3MF, and POV-Ray formats")
                : fallbackTip);
    }
    if (m_btnExportSelected) {
        m_btnExportSelected->setEnabled(m_v22CanExport && (m_cachedSelectedCount == 1) && !m_cachedAnyJobBusy);
        m_btnExportSelected->setToolTip(
            m_v22CanExport
                ? tr("Export the selected build-plate model to STL, OBJ, AMF, 3MF, or POV-Ray (select 1 part)")
                : fallbackTip);
    }
}

void IndustrialRibbonBar::setActiveGizmoMode(Infrastructure::GizmoMode mode) {
    if (!m_gizmoButtonGroup) return;
    if (auto* btn = m_gizmoButtonGroup->button(static_cast<int>(mode))) {
        const QSignalBlocker b(m_gizmoButtonGroup);
        btn->setChecked(true);
    }
}

void IndustrialRibbonBar::setRibbonCollapsed(bool collapsed, bool persist) {
    m_collapsed = collapsed;
    if (m_tabPages) {
        m_tabPages->setVisible(!m_collapsed);
    }
    if (m_collapseBtn) {
        m_collapseBtn->setText(m_collapsed ? QStringLiteral("▼") : QStringLiteral("▲"));
    }
    if (persist) {
        QSettings settings(QStringLiteral("ShahidMustafa"), QStringLiteral("MarcSLM"));
        settings.setValue(QStringLiteral("appearance/ribbonCollapsed"), m_collapsed);
    }
}

void IndustrialRibbonBar::refreshThemeIndicators(bool darkTheme) {
    if (m_qatThemeBtn) {
        m_qatThemeBtn->setText(darkTheme ? tr("Dark") : tr("Silver"));
    }
    if (m_btnViewTheme) {
        m_btnViewTheme->setText(darkTheme ? tr("Midnight\nDark") : tr("Brushed\nSilver"));
    }
}

void IndustrialRibbonBar::setAutoSupportsChecked(bool checked) {
    if (!m_chkAutoSupports) return;
    const QSignalBlocker b(m_chkAutoSupports);
    m_chkAutoSupports->setChecked(checked);
}

void IndustrialRibbonBar::setSupportsVisibleChecked(bool visible) {
    if (!m_btnSupportsVis) return;
    const QSignalBlocker b(m_btnSupportsVis);
    m_btnSupportsVis->setChecked(visible);
    m_btnSupportsVis->setText(visible ? tr("Supports:\nVisible") : tr("Supports:\nHidden"));
}

void IndustrialRibbonBar::setPlacementModeValue(MarcPlacementMode mode) {
    if (!m_placementCombo) return;
    const QSignalBlocker b(m_placementCombo);
    m_placementCombo->setCurrentIndex(mode == MARC_PLACEMENT_GUI_EXPLICIT_XYZ ? 0 : 1);
}

void IndustrialRibbonBar::setMachineProfiles(const QStringList& profileLabels, int selectedIndex) {
    if (!m_machineProfileCombo) return;
    const QSignalBlocker b(m_machineProfileCombo);
    m_machineProfileCombo->clear();
    m_machineProfileCombo->addItems(profileLabels);
    if (selectedIndex >= 0 && selectedIndex < m_machineProfileCombo->count()) {
        m_machineProfileCombo->setCurrentIndex(selectedIndex);
    }
}

void IndustrialRibbonBar::updateMachineControlState(bool machineRunning,
                                                    const QString& statusBadgeText,
                                                    bool hasSliceReadyToSend) {
    m_hasSliceReadyForMachine = hasSliceReadyToSend;
    if (m_btnOpenMachine) {
        m_btnOpenMachine->setText(machineRunning ? tr("Switch to\nMachine") : tr("Machine\nControl"));
    }
    if (m_qatMachineBtn) {
        m_qatMachineBtn->setText(machineRunning ? tr("Switch Machine") : tr("Machine"));
    }
    if (m_btnSendSlice) {
        m_btnSendSlice->setEnabled(m_hasSliceReadyForMachine && !m_cachedAnyJobBusy);
    }
    if (m_machineStateBadge) {
        m_machineStateBadge->setText(statusBadgeText);
    }
}

} // namespace Presentation
} // namespace MarcSLM
