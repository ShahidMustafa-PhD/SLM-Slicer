#ifndef MARCSLM_PRESENTATION_WIDGETS_CONFIGPARAMETERFORMWIDGET_HPP
#define MARCSLM_PRESENTATION_WIDGETS_CONFIGPARAMETERFORMWIDGET_HPP

#include "../../core/config/BuildConfig.hpp"
#include "../../core/config/BuildConfigSchema.hpp"

#include <QWidget>

#include <string>
#include <unordered_map>
#include <vector>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QGroupBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTabWidget;

namespace MarcSLM {
namespace Presentation {

class LaserScanStylesWidget;

/**
 * @brief Reusable schema-driven DMLS parameter editor supporting both:
 *        - Mode::Global: edits all 83 active parameters of a BuildConfig
 *        - Mode::PerPart: displays GlobalLocked parameters as read-only locked context
 *          and allows per-parameter override/reset on PerPartOverridable keys.
 */
class ConfigParameterFormWidget : public QWidget {
    Q_OBJECT

public:
    enum class Mode {
        Global = 0,
        PerPart
    };

    explicit ConfigParameterFormWidget(Mode mode, QWidget* parent = nullptr);
    ~ConfigParameterFormWidget() override = default;

    // Global mode API
    void setGlobalConfig(const Config::BuildConfig& config);
    Config::BuildConfig currentEffectiveConfig() const;
    void resetAllToSchemaDefaults();
    void setCurrentTabIndex(int index);

    // Per-part mode API
    void setPerPartContext(const Config::BuildConfig& globalBaseline,
                           const Config::BuildConfigOverrides& initialOverrides);
    Config::BuildConfigOverrides currentOverrides() const;
    void setOverrides(const Config::BuildConfigOverrides& overrides);
    void clearAllOverrides();
    int overrideCount() const noexcept { return static_cast<int>(m_overrides.size()); }

signals:
    void valuesChanged();

private:
    struct RowWidgets {
        const Config::ParameterSpec* spec = nullptr;
        QWidget* rowContainer = nullptr;
        QLabel* nameLabel = nullptr;
        QWidget* editor = nullptr;
        QLabel* badgeLabel = nullptr;
        QPushButton* resetKeyBtn = nullptr;
    };

    struct GroupEntry {
        std::string tab;
        std::string group;
        QGroupBox* box = nullptr;
        std::vector<std::string> keys;
    };

    void buildUi();
    void refreshAllWidgetsFromState();
    void updateRowVisualState(RowWidgets& row);
    void updateConditionalEnablement();
    void applySearchFilter();
    void onUserEditedKey(const std::string& key);
    void onResetSingleKey(const std::string& key);
    void onResetGroup(const std::string& tab, const std::string& group);
    Config::ParamValue readWidgetValue(const RowWidgets& row) const;
    void writeWidgetValue(RowWidgets& row, const Config::ParamValue& val);

    Mode m_mode = Mode::Global;
    Config::BuildConfig m_globalBaseline{};
    Config::BuildConfig m_workingGlobal{};
    Config::BuildConfigOverrides m_overrides{};

    QLineEdit* m_searchEdit = nullptr;
    QCheckBox* m_showOverriddenOnlyCheck = nullptr;
    QTabWidget* m_tabs = nullptr;
    LaserScanStylesWidget* m_stylesWidget = nullptr;

    std::unordered_map<std::string, RowWidgets> m_rows;
    std::vector<GroupEntry> m_groups;
    bool m_updatingWidgets = false;
};

} // namespace Presentation
} // namespace MarcSLM

#endif // MARCSLM_PRESENTATION_WIDGETS_CONFIGPARAMETERFORMWIDGET_HPP
