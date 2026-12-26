#ifndef MARCSLM_PRESENTATION_WIDGETS_GLOBALSETTINGSDIALOG_HPP
#define MARCSLM_PRESENTATION_WIDGETS_GLOBALSETTINGSDIALOG_HPP

#include "ConfigParameterFormWidget.hpp"
#include "../../core/config/BuildConfig.hpp"

#include <QDialog>
#include <QString>

class QLabel;
class QPushButton;

namespace MarcSLM {
namespace Presentation {

/**
 * @brief Graphical Global DMLS Settings Editor covering all active JSONC parameters.
 *
 * Saves updated commented JSONC directly into the active STL model directory
 * (`<stlDir>/marc_build_config.json`) or the currently loaded config path, and
 * immediately activates it for slicing and per-part GlobalLocked propagation.
 */
class GlobalSettingsDialog : public QDialog {
    Q_OBJECT

public:
    explicit GlobalSettingsDialog(QWidget* parent = nullptr);
    ~GlobalSettingsDialog() override = default;

    void openWithContext(const Config::BuildConfig& activeConfig,
                         const QString& activeConfigPath,
                         const QString& activeStlDirectory,
                         int initialTabIndex = 0);

signals:
    void globalConfigApplied(const QString& savedFilePath, const Config::BuildConfig& config);

private:
    void refreshStatusAndValidation();
    void onLoadFromFile();
    void onSaveAsFile();
    void onRestoreDefaults();
    void onApplyClicked();
    QString resolveTargetSavePath() const;

    ConfigParameterFormWidget* m_form = nullptr;
    QLabel* m_targetPathLabel = nullptr;
    QLabel* m_validationLabel = nullptr;
    QPushButton* m_applyButton = nullptr;

    Config::BuildConfig m_initialConfig{};
    QString m_activeConfigPath;
    QString m_activeStlDir;
};

} // namespace Presentation
} // namespace MarcSLM

#endif // MARCSLM_PRESENTATION_WIDGETS_GLOBALSETTINGSDIALOG_HPP
