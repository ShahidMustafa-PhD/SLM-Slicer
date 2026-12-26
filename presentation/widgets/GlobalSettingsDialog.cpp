#include "GlobalSettingsDialog.hpp"
#include "../theme/ThemeManager.hpp"
#include "../../infrastructure/config/JsoncConfigReader.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

namespace MarcSLM {
namespace Presentation {

GlobalSettingsDialog::GlobalSettingsDialog(QWidget* parent)
    : QDialog(parent)
{
    setWindowFlags(windowFlags() | Qt::WindowMinMaxButtonsHint);
    setWindowTitle(tr("Global DMLS Build & Laser Settings"));
    resize(1040, 740);
    setMinimumSize(880, 620);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(10);

    // Top path & profile toolbar card
    auto* topCard = new QWidget(this);
    topCard->setObjectName(QStringLiteral("dialogHeaderCard"));
    auto* topLayout = new QHBoxLayout(topCard);
    topLayout->setContentsMargins(12, 8, 12, 8);
    topLayout->setSpacing(8);

    auto* pathTitle = new QLabel(tr("Target Config File:"), topCard);
    pathTitle->setStyleSheet("QLabel { font-weight: 700; font-size: 12px; }");
    topLayout->addWidget(pathTitle);

    m_targetPathLabel = new QLabel(topCard);
    m_targetPathLabel->setStyleSheet("QLabel { color: #38BDF8; font-weight: 600; font-size: 12px; }");
    m_targetPathLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    topLayout->addWidget(m_targetPathLabel, 1);

    auto* loadBtn = new QPushButton(tr("Load JSONC..."), topCard);
    connect(loadBtn, &QPushButton::clicked, this, &GlobalSettingsDialog::onLoadFromFile);
    topLayout->addWidget(loadBtn);

    auto* saveAsBtn = new QPushButton(tr("Save As..."), topCard);
    connect(saveAsBtn, &QPushButton::clicked, this, &GlobalSettingsDialog::onSaveAsFile);
    topLayout->addWidget(saveAsBtn);

    root->addWidget(topCard);

    // Schema-driven parameter tabs
    m_form = new ConfigParameterFormWidget(ConfigParameterFormWidget::Mode::Global, this);
    connect(m_form, &ConfigParameterFormWidget::valuesChanged,
            this, &GlobalSettingsDialog::refreshStatusAndValidation);
    root->addWidget(m_form, 1);

    // Validation banner
    m_validationLabel = new QLabel(this);
    m_validationLabel->setWordWrap(true);
    root->addWidget(m_validationLabel);

    // Footer buttons
    auto* footer = new QHBoxLayout();
    footer->setSpacing(10);

    auto* defaultsBtn = new QPushButton(tr("Restore All Defaults"), this);
    connect(defaultsBtn, &QPushButton::clicked, this, &GlobalSettingsDialog::onRestoreDefaults);
    footer->addWidget(defaultsBtn);

    footer->addStretch();

    auto* cancelBtn = new QPushButton(tr("Cancel"), this);
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    footer->addWidget(cancelBtn);

    m_applyButton = new QPushButton(tr("Apply && Activate"), this);
    m_applyButton->setObjectName(QStringLiteral("primaryApplyBtn"));
    connect(m_applyButton, &QPushButton::clicked, this, &GlobalSettingsDialog::onApplyClicked);
    footer->addWidget(m_applyButton);

    root->addLayout(footer);
}

void GlobalSettingsDialog::openWithContext(const Config::BuildConfig& activeConfig,
                                           const QString& activeConfigPath,
                                           const QString& activeStlDirectory,
                                           int initialTabIndex) {
    m_initialConfig = activeConfig;
    m_activeConfigPath = activeConfigPath;
    m_activeStlDir = activeStlDirectory;

    m_form->setGlobalConfig(activeConfig);
    m_form->setCurrentTabIndex(initialTabIndex);
    refreshStatusAndValidation();
    show();
    raise();
    activateWindow();
}

QString GlobalSettingsDialog::resolveTargetSavePath() const {
    if (!m_activeConfigPath.isEmpty()) {
        return QDir::toNativeSeparators(m_activeConfigPath);
    }
    if (!m_activeStlDir.isEmpty() && QDir(m_activeStlDir).exists()) {
        return QDir::toNativeSeparators(QDir(m_activeStlDir).filePath(QStringLiteral("marc_build_config.json")));
    }
    const QString fallbackDir = QCoreApplication::instance()
                                    ? QCoreApplication::applicationDirPath()
                                    : QDir::currentPath();
    return QDir::toNativeSeparators(QDir(fallbackDir).filePath(QStringLiteral("marc_build_config.json")));
}

void GlobalSettingsDialog::refreshStatusAndValidation() {
    const Config::BuildConfig cur = m_form->currentEffectiveConfig();
    const bool dirty = !cur.equals(m_initialConfig);
    setWindowTitle(dirty ? tr("Global DMLS Build Settings *") : tr("Global DMLS Build Settings"));

    m_targetPathLabel->setText(resolveTargetSavePath());

    const std::vector<std::string> errors = cur.validate();
    if (errors.empty()) {
        QString msg = tr("All parameters valid. 'Apply & Activate' writes the unified JSONC (process parameters + 22 laser scan styles) and syncs attached per-part configs (Layer Thickness = %1 mm).")
                          .arg(cur.getDouble("layer_thickness", 0.2), 0, 'f', 3);
        const auto ved = cur.vedWarnings();
        if (!ved.empty()) {
            QStringList vl;
            for (const auto& w : ved) vl << QString::fromStdString(w);
            msg += tr("  VED advisory (above max_ved_warn_j_mm3): %1").arg(vl.join("; "));
        }
        m_validationLabel->setText(msg);
        m_validationLabel->setStyleSheet(
            ThemeManager::instance().isDark()
                ? "QLabel { background: rgba(16,185,129,0.18); color: #6EE7B7; border: 1px solid #10B981;"
                  " border-radius: 4px; padding: 6px 10px; font-size: 11px; }"
                : "QLabel { background: #EAFAF1; color: #1E8449; border: 1px solid #A9DFBF;"
                  " border-radius: 4px; padding: 6px 10px; font-size: 11px; }");
        m_applyButton->setEnabled(true);
    } else {
        QStringList list;
        for (const auto& e : errors) {
            list << QString::fromStdString(e);
        }
        m_validationLabel->setText(tr("Validation Error: %1").arg(list.join(" | ")));
        m_validationLabel->setStyleSheet(
            ThemeManager::instance().isDark()
                ? "QLabel { background: rgba(239,68,68,0.22); color: #FCA5A5; border: 1px solid #EF4444;"
                  " border-radius: 4px; padding: 6px 10px; font-size: 11px; font-weight: 600; }"
                : "QLabel { background: #FDEDEC; color: #C0392B; border: 1px solid #F5B7B1;"
                  " border-radius: 4px; padding: 6px 10px; font-size: 11px; font-weight: 600; }");
        m_applyButton->setEnabled(false);
    }
}

void GlobalSettingsDialog::onLoadFromFile() {
    const QString startDir = !m_activeStlDir.isEmpty()
                                 ? m_activeStlDir
                                 : QFileInfo(resolveTargetSavePath()).absolutePath();
    const QString path = QFileDialog::getOpenFileName(
        this,
        tr("Load Build Configuration (JSON / JSONC)"),
        startDir,
        tr("JSON / JSONC Files (*.json);;All Files (*)"));
    if (path.isEmpty()) {
        return;
    }

    Config::BuildConfig loaded;
    QString err;
    if (!Infrastructure::JsoncConfigReader::readFullBuildConfig(path, loaded, err)) {
        QMessageBox::warning(this, tr("Failed to Load Configuration"), err);
        return;
    }

    m_activeConfigPath = path;
    m_form->setGlobalConfig(loaded);
    refreshStatusAndValidation();
}

void GlobalSettingsDialog::onSaveAsFile() {
    const QString startPath = resolveTargetSavePath();
    const QString chosen = QFileDialog::getSaveFileName(
        this,
        tr("Save Global Build Configuration As"),
        startPath,
        tr("JSONC Configuration (*.json)"));
    if (chosen.isEmpty()) {
        return;
    }
    m_activeConfigPath = chosen;
    onApplyClicked();
}

void GlobalSettingsDialog::onRestoreDefaults() {
    m_form->resetAllToSchemaDefaults();
    refreshStatusAndValidation();
}

void GlobalSettingsDialog::onApplyClicked() {
    const Config::BuildConfig cfg = m_form->currentEffectiveConfig();
    const auto errors = cfg.validate();
    if (!errors.empty()) {
        refreshStatusAndValidation();
        return;
    }

    const QString targetPath = resolveTargetSavePath();
    QString writeErr;
    if (!Infrastructure::JsoncConfigReader::writeBuildConfigJsonc(
            targetPath,
            cfg,
            QStringLiteral("MarcSLM Master Global DMLS Build Configuration"),
            nullptr,
            writeErr)) {
        QMessageBox::critical(this, tr("Failed to Save Configuration"), writeErr);
        return;
    }

    m_activeConfigPath = targetPath;
    m_initialConfig = cfg;
    refreshStatusAndValidation();

    emit globalConfigApplied(targetPath, cfg);
    accept();
}

} // namespace Presentation
} // namespace MarcSLM
