#ifndef MARCSLM_PRESENTATION_WIDGETS_MESHINTERCONVERSIONDIALOG_HPP
#define MARCSLM_PRESENTATION_WIDGETS_MESHINTERCONVERSIONDIALOG_HPP

#include "../../infrastructure/MarcApiService.hpp"

#include <QDialog>
#include <QPointer>
#include <QString>

class QCheckBox;
class QCloseEvent;
class QComboBox;
class QDoubleSpinBox;
class QGroupBox;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QTextEdit;
class QThread;

namespace MarcSLM {
namespace Presentation {

/**
 * @brief Commercial CAD/AM 5x5 Mesh Interconversion & Loaded-Model Export Dialog.
 *
 * Supports two unified workflows backed by ABI v2.2:
 *  - Mode::FileToFile: standalone disk-to-disk conversion via `convert_mesh_file()`
 *  - Mode::ExportLoadedModel: exports a selected build-plate part via `export_loaded_model()`
 *    with optional baked world transform (`MARC_CONV_FLAG_APPLY_WORLD_TRAFO`)
 */
class MeshInterconversionDialog : public QDialog {
    Q_OBJECT

public:
    enum class Mode {
        FileToFile = 0,
        ExportLoadedModel = 1
    };

    explicit MeshInterconversionDialog(Infrastructure::MarcApiService* apiService,
                                       QWidget* parent = nullptr);
    ~MeshInterconversionDialog() override;

    MeshInterconversionDialog(const MeshInterconversionDialog&) = delete;
    MeshInterconversionDialog& operator=(const MeshInterconversionDialog&) = delete;

    void openFileToFile(const QString& initialDirectory);

    void openExportLoadedModel(const Infrastructure::LoadedModelExportRequest& seedRequest,
                               MarcMeshFormat initialTargetFormat = MARC_MESH_FORMAT_STL,
                               const QString& prechosenOutputPath = QString(),
                               bool autoStart = false);

signals:
    void logMessage(const QString& message);

protected:
    void closeEvent(QCloseEvent* event) override;
    void reject() override;

private:
    void buildUi();
    void populateFormatCombos();
    void updateDynamicFormatOptions();
    void sniffSourceFile(const QString& path);
    void syncDestinationExtensionWithTargetFormat();
    void browseSourceFile();
    void browseDestinationFile();
    void startOperation();
    void cancelAndJoinWorker();
    void setRunningUiState(bool running);
    void appendDiagnosticEntry(const Infrastructure::IoDiagnosticEntry& diag);
    void applyCompletionOutcome(const Infrastructure::MeshConvertOutcome& outcome);

    MarcMeshFormat currentSourceFormatOption() const;
    MarcMeshFormat currentTargetFormat() const;
    MarcPovAxisMode currentPovAxisMode() const;
    double currentUnitScaleOverride() const;
    std::uint32_t currentConvertFlags() const;

    Infrastructure::MarcApiService* m_apiService = nullptr;
    Infrastructure::MeshFormatCatalog m_catalog{};
    Mode m_mode = Mode::FileToFile;
    Infrastructure::LoadedModelExportRequest m_exportSeed{};
    MarcMeshFormat m_detectedSourceFormat = MARC_MESH_FORMAT_AUTO;

    // Source widgets (File-to-File vs Export Loaded Model)
    QGroupBox* m_sourceFileGroup = nullptr;
    QLineEdit* m_srcPathEdit = nullptr;
    QPushButton* m_srcBrowseBtn = nullptr;
    QLabel* m_detectedBadgeLabel = nullptr;
    QComboBox* m_srcFormatCombo = nullptr;

    QGroupBox* m_loadedPartGroup = nullptr;
    QLabel* m_loadedPartSummaryLabel = nullptr;

    // Target format & destination path
    QComboBox* m_dstFormatCombo = nullptr;
    QLineEdit* m_dstPathEdit = nullptr;
    QPushButton* m_dstBrowseBtn = nullptr;

    // Dynamic format-specific controls
    QWidget* m_stlTargetRow = nullptr;
    QComboBox* m_stlEncodingCombo = nullptr;

    QWidget* m_amfTargetRow = nullptr;
    QCheckBox* m_chkAmfCompressed = nullptr;

    QWidget* m_povTargetRow = nullptr;
    QComboBox* m_povMeshSyntaxCombo = nullptr;

    QWidget* m_povAxisRow = nullptr;
    QComboBox* m_povAxisCombo = nullptr;

    // Geometry, unit & safety options
    QComboBox* m_unitPresetCombo = nullptr;
    QDoubleSpinBox* m_unitCustomSpin = nullptr;
    QCheckBox* m_chkBakeWorldTrafo = nullptr;
    QCheckBox* m_chkRepairMesh = nullptr;
    QCheckBox* m_chkCenterXy = nullptr;
    QCheckBox* m_chkDropZ0 = nullptr;
    QCheckBox* m_chkOverwrite = nullptr;
    QCheckBox* m_chkCreateDirs = nullptr;

    // Live execution, diagnostics & completion summary
    QLabel* m_stageStatusLabel = nullptr;
    QProgressBar* m_progressBar = nullptr;
    QTextEdit* m_diagnosticsLog = nullptr;
    QGroupBox* m_summaryGroup = nullptr;
    QLabel* m_summaryMetricsLabel = nullptr;
    QPushButton* m_openFolderBtn = nullptr;
    QString m_lastResolvedOutputPath;

    // Footer buttons & worker state
    QPushButton* m_runBtn = nullptr;
    QPushButton* m_cancelBtn = nullptr;
    QPushButton* m_closeBtn = nullptr;
    QPointer<QThread> m_workerThread;
    QString m_lastDirectory;
};

} // namespace Presentation
} // namespace MarcSLM

#endif // MARCSLM_PRESENTATION_WIDGETS_MESHINTERCONVERSIONDIALOG_HPP
