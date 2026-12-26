#ifndef MARCSLM_PRESENTATION_WIDGETS_LASERSCANSTYLESWIDGET_HPP
#define MARCSLM_PRESENTATION_WIDGETS_LASERSCANSTYLESWIDGET_HPP

#include "../../core/config/BuildConfig.hpp"
#include "../../core/config/BuildConfigSchema.hpp"

#include <QWidget>
#include <string>

class QComboBox;
class QDoubleSpinBox;
class QGroupBox;
class QLabel;
class QPushButton;
class QSpinBox;
class QTableWidget;

namespace MarcSLM {
namespace Presentation {

/**
 * @brief Master-detail editor for all 22 DMLS thermal-segment laser & galvo scanner styles
 *        ("buildStyles" in the unified JSONC config).
 *
 * Works in both Global mode (edits BuildConfig::m_buildStyles directly) and PerPart mode
 * (records sparse per-segment field overrides in BuildConfigOverrides as "buildStyles.<id>.<field>").
 */
class LaserScanStylesWidget : public QWidget {
    Q_OBJECT

public:
    enum class EditMode {
        Global = 0,
        PerPart
    };

    explicit LaserScanStylesWidget(EditMode mode, QWidget* parent = nullptr);
    ~LaserScanStylesWidget() override = default;

    // State binding (pointers owned by parent ConfigParameterFormWidget)
    void bindGlobalState(Config::BuildConfig* workingGlobal);
    void bindPerPartState(const Config::BuildConfig* globalBaseline,
                          Config::BuildConfigOverrides* workingOverrides);

    void refreshFromBoundState();
    void setFilter(const QString& searchQuery, bool onlyOverridden);

signals:
    void stylesModified();

private:
    Config::BuildConfig resolvedConfig() const;
    const Config::LaserBuildStyle* currentSelectedStyle(const Config::BuildConfig& eff) const;
    int countStyleOverrides(int styleId) const;
    bool isStyleModifiedFromDefault(const Config::LaserBuildStyle& st) const;

    void buildUi();
    void syncEditorBoundsWithLimits(const Config::BuildConfig& eff);
    void populateTableRows(const Config::BuildConfig& eff);
    void loadSelectedStyleIntoInspector(const Config::BuildConfig& eff);
    void applyRowVisibilityFilter(const Config::BuildConfig& eff);

    void onFieldEdited(std::string_view fieldName, const Config::ParamValue& val);
    void onResetSelectedSegment();
    void onResetAllSegments();
    void onCopyGalvoTimingsToVisible();

    EditMode m_mode = EditMode::Global;
    Config::BuildConfig* m_workingGlobal = nullptr;
    const Config::BuildConfig* m_globalBaseline = nullptr;
    Config::BuildConfigOverrides* m_overrides = nullptr;

    int m_selectedStyleId = 1;
    QString m_searchQuery;
    bool m_onlyOverridden = false;
    bool m_updatingUi = false;

    // Toolbar & table
    QComboBox* m_categoryCombo = nullptr;
    QPushButton* m_copyGalvoBtn = nullptr;
    QPushButton* m_resetAllStylesBtn = nullptr;
    QTableWidget* m_table = nullptr;

    // Selected segment detail editor card
    QGroupBox* m_detailBox = nullptr;
    QLabel* m_segmentHeaderLabel = nullptr;
    QPushButton* m_resetSegmentBtn = nullptr;

    QSpinBox* m_spnLaserId = nullptr;
    QComboBox* m_cmbLaserMode = nullptr;
    QDoubleSpinBox* m_dspLaserPower = nullptr;
    QDoubleSpinBox* m_dspLaserSpeed = nullptr;
    QDoubleSpinBox* m_dspLaserFocus = nullptr;
    QDoubleSpinBox* m_dspHatchSpacing = nullptr;

    QDoubleSpinBox* m_dspPointDistance = nullptr;
    QSpinBox* m_spnPointDelay = nullptr;
    QSpinBox* m_spnPointExposure = nullptr;
    QLabel* m_lblLockedLayerThickness = nullptr;
    QLabel* m_lblVedBadge = nullptr;

    QDoubleSpinBox* m_dspJumpSpeed = nullptr;
    QDoubleSpinBox* m_dspJumpDelay = nullptr;
    QLabel* m_lblJumpTicks = nullptr;
    QDoubleSpinBox* m_dspMarkDelay = nullptr;
    QLabel* m_lblMarkTicks = nullptr;
    QDoubleSpinBox* m_dspPolygonDelay = nullptr;
    QLabel* m_lblPolygonTicks = nullptr;
};

} // namespace Presentation
} // namespace MarcSLM

#endif // MARCSLM_PRESENTATION_WIDGETS_LASERSCANSTYLESWIDGET_HPP
