#ifndef MARCSLM_PRESENTATION_WIDGETS_SVGVECTORCANVASWIDGET_HPP
#define MARCSLM_PRESENTATION_WIDGETS_SVGVECTORCANVASWIDGET_HPP

#include "../../core/svg/SvgLayerData.hpp"

#include <QColor>
#include <QPoint>
#include <QPointF>
#include <QWidget>

#include <array>
#include <memory>

namespace MarcSLM {
namespace Presentation {

/**
 * @brief High-DPI, infinite-sharpness 2D DMLS scan-vector canvas (10% to 50,000% zoom).
 *
 * Renders parsed SvgLayerData directly via QPainter with frustum culling, adaptive
 * mm/um CAD grid, dynamic scale bar, onion-skin previous-layer ghosting, per-group
 * visibility filtering, Dark/Light themes, and cosmetic vs. physical laser stroke modes.
 * Preserves zoom & pan strictly across layer scrubbing.
 */
class SvgVectorCanvasWidget : public QWidget {
    Q_OBJECT

public:
    static constexpr double kMinZoomFactor = 0.10;   // 10%
    static constexpr double kMaxZoomFactor = 500.0;  // 50,000% (500x)
    static constexpr int kSliderResolution = 1000;

    explicit SvgVectorCanvasWidget(QWidget* parent = nullptr);
    ~SvgVectorCanvasWidget() override = default;

    void setLayerData(std::shared_ptr<const Svg::SvgLayerData> currentLayer,
                      std::shared_ptr<const Svg::SvgLayerData> previousLayer = nullptr);
    void clearCanvas();

    void setDefaultPlateRadiusMm(double radiusMm);

    // Zoom & pan controls (1.0 = 100% Fit Build Plate)
    double zoomFactor() const noexcept { return m_zoomFactor; }
    void setZoomFactor(double factor);
    void zoomInStep();
    void zoomOutStep();
    void fitToBuildPlate();
    void fitToVectors();

    // Logarithmic slider helpers [0 .. kSliderResolution] <-> [kMinZoomFactor .. kMaxZoomFactor]
    static int zoomToSliderValue(double factor) noexcept;
    static double sliderValueToZoom(int sliderValue) noexcept;

    // Display toggles
    void setDarkTheme(bool dark);
    bool isDarkTheme() const noexcept { return m_darkTheme; }

    void setCosmeticStrokes(bool cosmetic);
    bool cosmeticStrokes() const noexcept { return m_cosmeticStrokes; }

    void setShowGrid(bool show);
    bool showGrid() const noexcept { return m_showGrid; }

    void setOnionSkinEnabled(bool enabled);
    bool onionSkinEnabled() const noexcept { return m_onionSkinEnabled; }

    void setGroupVisible(Svg::ScanVectorGroup group, bool visible);
    bool isGroupVisible(Svg::ScanVectorGroup group) const noexcept;

    void setEmptyStateMessage(const QString& title, const QString& subtitle);

    static QColor colorForGroup(Svg::ScanVectorGroup group, bool darkTheme) noexcept;

signals:
    void zoomFactorChanged(double newFactor);
    void cursorWorldPositionChanged(double xMm, double yMm, bool insideCanvas);

protected:
    void paintEvent(QPaintEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    double baseFitPixelsPerMm() const noexcept;
    double effectivePixelsPerMm() const noexcept;
    double activePlateRadiusMm() const noexcept;
    QPointF worldToScreen(double xMm, double yMm) const noexcept;
    QPointF screenToWorld(const QPointF& screenPos) const noexcept;

    void drawGridAndBuildPlate(QPainter& painter, const Svg::Aabb2D& viewBoundsMm) const;
    void drawLayerVectors(QPainter& painter,
                          const Svg::SvgLayerData& layer,
                          const Svg::Aabb2D& viewBoundsMm,
                          bool asOnionGhost) const;
    void drawScaleBarOverlay(QPainter& painter) const;
    void drawEmptyStateOverlay(QPainter& painter) const;

    std::shared_ptr<const Svg::SvgLayerData> m_currentLayer;
    std::shared_ptr<const Svg::SvgLayerData> m_previousLayer;

    double m_defaultPlateRadiusMm = 80.0;
    double m_zoomFactor = 1.0;
    QPointF m_panCenterMm{0.0, 0.0};

    bool m_darkTheme = true;
    bool m_cosmeticStrokes = true;
    bool m_showGrid = true;
    bool m_onionSkinEnabled = false;
    std::array<bool, Svg::kScanVectorGroupCount> m_groupVisible{};

    bool m_isPanning = false;
    QPoint m_lastPanMousePos;

    QString m_emptyTitle;
    QString m_emptySubtitle;
};

} // namespace Presentation
} // namespace MarcSLM

#endif // MARCSLM_PRESENTATION_WIDGETS_SVGVECTORCANVASWIDGET_HPP
