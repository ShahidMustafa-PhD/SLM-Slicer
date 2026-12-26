#include "SvgVectorCanvasWidget.hpp"

#include <QFontMetrics>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <vector>

namespace MarcSLM {
namespace Presentation {

SvgVectorCanvasWidget::SvgVectorCanvasWidget(QWidget* parent)
    : QWidget(parent)
    , m_emptyTitle(tr("No SVG Layers Loaded"))
    , m_emptySubtitle(tr("Select or browse to a Layers folder containing sliced .svg files."))
{
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setMinimumSize(360, 320);
    m_groupVisible.fill(true);
}

QColor SvgVectorCanvasWidget::colorForGroup(Svg::ScanVectorGroup group, bool darkTheme) noexcept {
    if (darkTheme) {
        switch (group) {
            case Svg::ScanVectorGroup::CoreContourVolume:   return QColor(241, 245, 249); // Crisp Ice-White
            case Svg::ScanVectorGroup::CoreContourOverhang: return QColor(255, 92, 119);  // Vivid Coral-Red
            case Svg::ScanVectorGroup::CoreContourHatch:    return QColor(199, 125, 255); // Bright Violet
            case Svg::ScanVectorGroup::CoreNormalHatch:     return QColor(52, 211, 153);  // Emerald Green
            case Svg::ScanVectorGroup::SupportContour:      return QColor(77, 163, 255);  // Electric Blue
            case Svg::ScanVectorGroup::SupportHatch:        return QColor(218, 188, 72);  // Warm Olive-Gold
            case Svg::ScanVectorGroup::PointSequence:       return QColor(45, 212, 191);  // Cyan-Teal
            case Svg::ScanVectorGroup::Other:               return QColor(148, 163, 184); // Slate
        }
    } else {
        switch (group) {
            case Svg::ScanVectorGroup::CoreContourVolume:   return QColor(15, 23, 42);    // Deep Ink Black
            case Svg::ScanVectorGroup::CoreContourOverhang: return QColor(185, 28, 28);   // Crimson Maroon
            case Svg::ScanVectorGroup::CoreContourHatch:    return QColor(126, 34, 206);  // Royal Purple
            case Svg::ScanVectorGroup::CoreNormalHatch:     return QColor(21, 128, 61);   // Forest Green
            case Svg::ScanVectorGroup::SupportContour:      return QColor(29, 78, 216);   // Cobalt Navy
            case Svg::ScanVectorGroup::SupportHatch:        return QColor(133, 108, 12);  // Dark Olive
            case Svg::ScanVectorGroup::PointSequence:       return QColor(15, 118, 110);  // Deep Teal
            case Svg::ScanVectorGroup::Other:               return QColor(71, 85, 105);   // Slate
        }
    }
    return QColor(148, 163, 184);
}

int SvgVectorCanvasWidget::zoomToSliderValue(double factor) noexcept {
    const double clamped = std::clamp(factor, kMinZoomFactor, kMaxZoomFactor);
    const double ratio = std::log(clamped / kMinZoomFactor) / std::log(kMaxZoomFactor / kMinZoomFactor);
    return std::clamp(static_cast<int>(std::lround(ratio * kSliderResolution)), 0, kSliderResolution);
}

double SvgVectorCanvasWidget::sliderValueToZoom(int sliderValue) noexcept {
    const double t = std::clamp(static_cast<double>(sliderValue) / static_cast<double>(kSliderResolution), 0.0, 1.0);
    return kMinZoomFactor * std::pow(kMaxZoomFactor / kMinZoomFactor, t);
}

void SvgVectorCanvasWidget::setLayerData(std::shared_ptr<const Svg::SvgLayerData> currentLayer,
                                         std::shared_ptr<const Svg::SvgLayerData> previousLayer) {
    m_currentLayer = std::move(currentLayer);
    m_previousLayer = std::move(previousLayer);
    // Deliberately preserve m_zoomFactor and m_panCenterMm across layer scrubbing!
    update();
}

void SvgVectorCanvasWidget::clearCanvas() {
    m_currentLayer.reset();
    m_previousLayer.reset();
    update();
}

void SvgVectorCanvasWidget::setDefaultPlateRadiusMm(double radiusMm) {
    if (radiusMm > 10.0) {
        m_defaultPlateRadiusMm = radiusMm;
        update();
    }
}

void SvgVectorCanvasWidget::setZoomFactor(double factor) {
    const double clamped = std::clamp(factor, kMinZoomFactor, kMaxZoomFactor);
    if (std::abs(clamped - m_zoomFactor) < 1e-6) return;
    m_zoomFactor = clamped;
    emit zoomFactorChanged(m_zoomFactor);
    update();
}

void SvgVectorCanvasWidget::zoomInStep() {
    setZoomFactor(m_zoomFactor * 1.35);
}

void SvgVectorCanvasWidget::zoomOutStep() {
    setZoomFactor(m_zoomFactor / 1.35);
}

void SvgVectorCanvasWidget::fitToBuildPlate() {
    m_panCenterMm = QPointF(0.0, 0.0);
    setZoomFactor(1.0);
    update();
}

void SvgVectorCanvasWidget::fitToVectors() {
    if (!m_currentLayer || !m_currentLayer->vectorBoundsMm.isValid()) {
        fitToBuildPlate();
        return;
    }
    const Svg::Aabb2D& b = m_currentLayer->vectorBoundsMm;
    m_panCenterMm = QPointF(0.5 * (b.minX + b.maxX), 0.5 * (b.minY + b.maxY));

    const double spanMm = std::max({b.width(), b.height(), 1.0}) * 1.22;
    const double plateSpanMm = activePlateRadiusMm() * 2.25;
    setZoomFactor(plateSpanMm / spanMm);
    update();
}

void SvgVectorCanvasWidget::setDarkTheme(bool dark) {
    if (m_darkTheme == dark) return;
    m_darkTheme = dark;
    update();
}

void SvgVectorCanvasWidget::setCosmeticStrokes(bool cosmetic) {
    if (m_cosmeticStrokes == cosmetic) return;
    m_cosmeticStrokes = cosmetic;
    update();
}

void SvgVectorCanvasWidget::setShowGrid(bool show) {
    if (m_showGrid == show) return;
    m_showGrid = show;
    update();
}

void SvgVectorCanvasWidget::setOnionSkinEnabled(bool enabled) {
    if (m_onionSkinEnabled == enabled) return;
    m_onionSkinEnabled = enabled;
    update();
}

void SvgVectorCanvasWidget::setGroupVisible(Svg::ScanVectorGroup group, bool visible) {
    const auto idx = static_cast<std::size_t>(group);
    if (idx < Svg::kScanVectorGroupCount && m_groupVisible[idx] != visible) {
        m_groupVisible[idx] = visible;
        update();
    }
}

bool SvgVectorCanvasWidget::isGroupVisible(Svg::ScanVectorGroup group) const noexcept {
    const auto idx = static_cast<std::size_t>(group);
    return (idx < Svg::kScanVectorGroupCount) ? m_groupVisible[idx] : true;
}

void SvgVectorCanvasWidget::setEmptyStateMessage(const QString& title, const QString& subtitle) {
    m_emptyTitle = title;
    m_emptySubtitle = subtitle;
    update();
}

double SvgVectorCanvasWidget::activePlateRadiusMm() const noexcept {
    if (m_currentLayer && m_currentLayer->plate.plateRadiusMm > 10.0) {
        return m_currentLayer->plate.plateRadiusMm;
    }
    return m_defaultPlateRadiusMm;
}

double SvgVectorCanvasWidget::baseFitPixelsPerMm() const noexcept {
    const double minSidePx = static_cast<double>(std::max(64, std::min(width(), height())));
    const double worldSpanMm = activePlateRadiusMm() * 2.25;
    return minSidePx / std::max(10.0, worldSpanMm);
}

double SvgVectorCanvasWidget::effectivePixelsPerMm() const noexcept {
    return baseFitPixelsPerMm() * m_zoomFactor;
}

QPointF SvgVectorCanvasWidget::worldToScreen(double xMm, double yMm) const noexcept {
    const double ppm = effectivePixelsPerMm();
    const double sx = 0.5 * static_cast<double>(width()) + (xMm - m_panCenterMm.x()) * ppm;
    const double sy = 0.5 * static_cast<double>(height()) - (yMm - m_panCenterMm.y()) * ppm;
    return QPointF(sx, sy);
}

QPointF SvgVectorCanvasWidget::screenToWorld(const QPointF& screenPos) const noexcept {
    const double ppm = std::max(1e-9, effectivePixelsPerMm());
    const double xMm = m_panCenterMm.x() + (screenPos.x() - 0.5 * static_cast<double>(width())) / ppm;
    const double yMm = m_panCenterMm.y() - (screenPos.y() - 0.5 * static_cast<double>(height())) / ppm;
    return QPointF(xMm, yMm);
}

void SvgVectorCanvasWidget::paintEvent(QPaintEvent* /*event*/) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QColor bgColor = m_darkTheme ? QColor(20, 24, 31) : QColor(248, 250, 252);
    painter.fillRect(rect(), bgColor);

    const QPointF topLeftMm = screenToWorld(QPointF(0.0, 0.0));
    const QPointF botRightMm = screenToWorld(QPointF(static_cast<double>(width()), static_cast<double>(height())));
    Svg::Aabb2D viewBoundsMm;
    viewBoundsMm.expand(topLeftMm.x(), topLeftMm.y());
    viewBoundsMm.expand(botRightMm.x(), botRightMm.y());

    drawGridAndBuildPlate(painter, viewBoundsMm);

    if (!m_currentLayer) {
        drawEmptyStateOverlay(painter);
        return;
    }

    if (m_onionSkinEnabled && m_previousLayer && !m_previousLayer->isEmpty()) {
        drawLayerVectors(painter, *m_previousLayer, viewBoundsMm, true);
    }

    drawLayerVectors(painter, *m_currentLayer, viewBoundsMm, false);
    drawScaleBarOverlay(painter);
}

void SvgVectorCanvasWidget::drawGridAndBuildPlate(QPainter& painter, const Svg::Aabb2D& viewBoundsMm) const {
    const double ppm = effectivePixelsPerMm();
    const double R = activePlateRadiusMm();

    if (m_showGrid) {
        // Choose adaptive minor grid step so lines stay ~25..120 px apart across 1x..500x zoom
        static constexpr double kCandidateSteps[] = {50.0, 20.0, 10.0, 5.0, 2.0, 1.0, 0.5, 0.2, 0.1, 0.05, 0.02, 0.01};
        double minorStepMm = 10.0;
        for (double s : kCandidateSteps) {
            if (s * ppm >= 28.0) {
                minorStepMm = s;
            }
        }
        const double majorStepMm = minorStepMm * 5.0;

        const QColor minorCol = m_darkTheme ? QColor(255, 255, 255, 18) : QColor(15, 23, 42, 18);
        const QColor majorCol = m_darkTheme ? QColor(255, 255, 255, 38) : QColor(15, 23, 42, 36);
        const QColor axisCol  = m_darkTheme ? QColor(125, 211, 252, 85) : QColor(30, 64, 175, 90);

        QPen minorPen(minorCol, 1.0);
        minorPen.setCosmetic(true);
        QPen majorPen(majorCol, 1.0);
        majorPen.setCosmetic(true);

        const int ix0 = static_cast<int>(std::floor(viewBoundsMm.minX / minorStepMm));
        const int ix1 = static_cast<int>(std::ceil(viewBoundsMm.maxX / minorStepMm));
        if (ix1 - ix0 <= 600) {
            for (int ix = ix0; ix <= ix1; ++ix) {
                const double x = static_cast<double>(ix) * minorStepMm;
                const bool isMajor = (std::abs(std::remainder(x, majorStepMm)) < minorStepMm * 0.1);
                painter.setPen(isMajor ? majorPen : minorPen);
                const double sx = worldToScreen(x, 0.0).x();
                painter.drawLine(QPointF(sx, 0.0), QPointF(sx, static_cast<double>(height())));
            }
        }

        const int iy0 = static_cast<int>(std::floor(viewBoundsMm.minY / minorStepMm));
        const int iy1 = static_cast<int>(std::ceil(viewBoundsMm.maxY / minorStepMm));
        if (iy1 - iy0 <= 600) {
            for (int iy = iy0; iy <= iy1; ++iy) {
                const double y = static_cast<double>(iy) * minorStepMm;
                const bool isMajor = (std::abs(std::remainder(y, majorStepMm)) < minorStepMm * 0.1);
                painter.setPen(isMajor ? majorPen : minorPen);
                const double sy = worldToScreen(0.0, y).y();
                painter.drawLine(QPointF(0.0, sy), QPointF(static_cast<double>(width()), sy));
            }
        }

        // Origin X=0, Y=0 dashed axes
        QPen axisPen(axisCol, 1.15, Qt::DashLine);
        axisPen.setCosmetic(true);
        painter.setPen(axisPen);
        const QPointF originScreen = worldToScreen(0.0, 0.0);
        painter.drawLine(QPointF(0.0, originScreen.y()), QPointF(static_cast<double>(width()), originScreen.y()));
        painter.drawLine(QPointF(originScreen.x(), 0.0), QPointF(originScreen.x(), static_cast<double>(height())));
    }

    // Circular build-plate boundary
    const QPointF centerScreen = worldToScreen(0.0, 0.0);
    const double rPx = R * ppm;
    QPen platePen(m_darkTheme ? QColor(148, 163, 184, 150) : QColor(51, 65, 85, 175), 1.6);
    platePen.setCosmetic(true);
    painter.setPen(platePen);
    painter.setBrush(Qt::NoBrush);
    painter.drawEllipse(centerScreen, rPx, rPx);
}

void SvgVectorCanvasWidget::drawLayerVectors(QPainter& painter,
                                             const Svg::SvgLayerData& layer,
                                             const Svg::Aabb2D& viewBoundsMm,
                                             bool asOnionGhost) const {
    const double ppm = effectivePixelsPerMm();
    const double marginMm = 2.0 / std::max(1e-6, ppm);

    // Batch polylines per scan-vector group so QPainter switches pens at most 8 times per frame!
    std::array<QPainterPath, Svg::kScanVectorGroupCount> groupPaths;
    std::array<bool, Svg::kScanVectorGroupCount> groupHasData{};
    std::array<double, Svg::kScanVectorGroupCount> groupStrokeMm{};
    groupStrokeMm.fill(0.02);

    for (const Svg::ScanPolyline& poly : layer.polylines) {
        if (poly.points.size() < 2) continue;
        const auto gIdx = static_cast<std::size_t>(poly.group);
        if (gIdx >= Svg::kScanVectorGroupCount || !m_groupVisible[gIdx]) continue;

        groupStrokeMm[gIdx] = poly.strokeWidthMm;

        if (poly.points.size() == 2) {
            // Fast 2-point hatch segment AABB frustum reject
            const Svg::Point2D& p0 = poly.points[0];
            const Svg::Point2D& p1 = poly.points[1];
            const double minX = std::min(p0.x, p1.x);
            const double maxX = std::max(p0.x, p1.x);
            const double minY = std::min(p0.y, p1.y);
            const double maxY = std::max(p0.y, p1.y);
            if (maxX < viewBoundsMm.minX - marginMm || minX > viewBoundsMm.maxX + marginMm ||
                maxY < viewBoundsMm.minY - marginMm || minY > viewBoundsMm.maxY + marginMm) {
                continue;
            }
            groupPaths[gIdx].moveTo(worldToScreen(p0.x, p0.y));
            groupPaths[gIdx].lineTo(worldToScreen(p1.x, p1.y));
            groupHasData[gIdx] = true;
        } else {
            Svg::Aabb2D polyBox;
            for (const Svg::Point2D& pt : poly.points) {
                polyBox.expand(pt);
            }
            if (polyBox.maxX < viewBoundsMm.minX - marginMm ||
                polyBox.minX > viewBoundsMm.maxX + marginMm ||
                polyBox.maxY < viewBoundsMm.minY - marginMm ||
                polyBox.minY > viewBoundsMm.maxY + marginMm) {
                continue;
            }
            QPainterPath& path = groupPaths[gIdx];
            path.moveTo(worldToScreen(poly.points[0].x, poly.points[0].y));
            for (std::size_t k = 1; k < poly.points.size(); ++k) {
                path.lineTo(worldToScreen(poly.points[k].x, poly.points[k].y));
            }
            groupHasData[gIdx] = true;
        }
    }

    // Draw hatches first, then contours on top so part perimeters always read crisply over hatch ends
    static constexpr Svg::ScanVectorGroup kDrawOrder[Svg::kScanVectorGroupCount] = {
        Svg::ScanVectorGroup::SupportHatch,
        Svg::ScanVectorGroup::CoreNormalHatch,
        Svg::ScanVectorGroup::CoreContourHatch,
        Svg::ScanVectorGroup::Other,
        Svg::ScanVectorGroup::SupportContour,
        Svg::ScanVectorGroup::PointSequence,
        Svg::ScanVectorGroup::CoreContourVolume,
        Svg::ScanVectorGroup::CoreContourOverhang
    };

    painter.setBrush(Qt::NoBrush);
    for (Svg::ScanVectorGroup grp : kDrawOrder) {
        const auto gIdx = static_cast<std::size_t>(grp);
        if (!groupHasData[gIdx]) continue;

        QColor col = asOnionGhost
                         ? (m_darkTheme ? QColor(148, 163, 184, 58) : QColor(100, 116, 139, 62))
                         : colorForGroup(grp, m_darkTheme);

        const bool isContour = (grp == Svg::ScanVectorGroup::CoreContourVolume ||
                                grp == Svg::ScanVectorGroup::CoreContourOverhang ||
                                grp == Svg::ScanVectorGroup::SupportContour);

        double penWidthPx = isContour ? 1.65 : 1.05;
        if (!m_cosmeticStrokes) {
            penWidthPx = std::max(1.0, groupStrokeMm[gIdx] * ppm);
        }
        if (asOnionGhost) {
            penWidthPx = 1.0;
        }

        QPen pen(col, penWidthPx, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        pen.setCosmetic(true);
        painter.setPen(pen);
        painter.drawPath(groupPaths[gIdx]);
    }
}

void SvgVectorCanvasWidget::drawScaleBarOverlay(QPainter& painter) const {
    const double ppm = effectivePixelsPerMm();
    if (ppm <= 0.0) return;

    // Pick clean 1-2-5 scale bar length fitting inside ~70..160 screen pixels
    static constexpr double kBarLengthsMm[] = {
        100.0, 50.0, 20.0, 10.0, 5.0, 2.0, 1.0, 0.5, 0.2, 0.1, 0.05, 0.02, 0.01
    };
    double barMm = 10.0;
    for (double cand : kBarLengthsMm) {
        const double px = cand * ppm;
        if (px >= 55.0 && px <= 175.0) {
            barMm = cand;
            break;
        }
    }
    const double barPx = barMm * ppm;

    QString label;
    if (barMm >= 1.0) {
        label = QStringLiteral("%1 mm").arg(barMm, 0, 'f', (barMm >= 10.0) ? 0 : 1);
    } else {
        label = QStringLiteral("%1 µm").arg(barMm * 1000.0, 0, 'f', 0);
    }

    const int margin = 14;
    const double x0 = static_cast<double>(margin + 8);
    const double y0 = static_cast<double>(height() - margin - 8);

    const QRectF pillRect(margin, height() - margin - 34, std::max(84.0, barPx + 18.0), 30.0);
    painter.setPen(Qt::NoPen);
    painter.setBrush(m_darkTheme ? QColor(15, 23, 42, 195) : QColor(255, 255, 255, 215));
    painter.drawRoundedRect(pillRect, 5.0, 5.0);

    const QColor fg = m_darkTheme ? QColor(226, 232, 240) : QColor(30, 41, 59);
    QPen barPen(fg, 2.0);
    barPen.setCosmetic(true);
    painter.setPen(barPen);
    painter.drawLine(QPointF(x0, y0), QPointF(x0 + barPx, y0));
    painter.drawLine(QPointF(x0, y0 - 4.0), QPointF(x0, y0 + 2.0));
    painter.drawLine(QPointF(x0 + barPx, y0 - 4.0), QPointF(x0 + barPx, y0 + 2.0));

    QFont f = font();
    f.setPointSize(8);
    f.setBold(true);
    painter.setFont(f);
    painter.drawText(QRectF(x0, y0 - 20.0, std::max(68.0, barPx), 15.0), Qt::AlignLeft | Qt::AlignVCenter, label);
}

void SvgVectorCanvasWidget::drawEmptyStateOverlay(QPainter& painter) const {
    const QColor titleCol = m_darkTheme ? QColor(226, 232, 240) : QColor(30, 41, 59);
    const QColor subCol   = m_darkTheme ? QColor(148, 163, 184) : QColor(100, 116, 139);

    QFont titleFont = font();
    titleFont.setPointSize(12);
    titleFont.setBold(true);
    painter.setFont(titleFont);
    painter.setPen(titleCol);
    painter.drawText(rect().adjusted(24, -22, -24, -22), Qt::AlignCenter, m_emptyTitle);

    QFont subFont = font();
    subFont.setPointSize(9);
    painter.setFont(subFont);
    painter.setPen(subCol);
    painter.drawText(rect().adjusted(24, 24, -24, 24), Qt::AlignCenter, m_emptySubtitle);
}

void SvgVectorCanvasWidget::wheelEvent(QWheelEvent* event) {
    const double delta = static_cast<double>(event->angleDelta().y());
    if (std::abs(delta) < 1e-3) {
        event->ignore();
        return;
    }

    const QPointF cursorScreen = event->position();
    const QPointF worldUnderCursor = screenToWorld(cursorScreen);

    const double stepFactor = std::pow(1.20, delta / 120.0);
    const double newZoom = std::clamp(m_zoomFactor * stepFactor, kMinZoomFactor, kMaxZoomFactor);
    if (std::abs(newZoom - m_zoomFactor) > 1e-9) {
        m_zoomFactor = newZoom;
        const double newPpm = std::max(1e-9, effectivePixelsPerMm());
        // Keep worldUnderCursor locked right beneath cursorScreen
        m_panCenterMm.setX(worldUnderCursor.x() - (cursorScreen.x() - 0.5 * static_cast<double>(width())) / newPpm);
        m_panCenterMm.setY(worldUnderCursor.y() + (cursorScreen.y() - 0.5 * static_cast<double>(height())) / newPpm);
        emit zoomFactorChanged(m_zoomFactor);
        update();
    }
    event->accept();
}

void SvgVectorCanvasWidget::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton || event->button() == Qt::MiddleButton) {
        m_isPanning = true;
        m_lastPanMousePos = event->pos();
        setCursor(Qt::ClosedHandCursor);
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void SvgVectorCanvasWidget::mouseMoveEvent(QMouseEvent* event) {
    if (m_isPanning) {
        const QPoint delta = event->pos() - m_lastPanMousePos;
        m_lastPanMousePos = event->pos();
        const double ppm = std::max(1e-9, effectivePixelsPerMm());
        m_panCenterMm.rx() -= static_cast<double>(delta.x()) / ppm;
        m_panCenterMm.ry() += static_cast<double>(delta.y()) / ppm;
        update();
    }
    const QPointF worldPt = screenToWorld(event->position());
    emit cursorWorldPositionChanged(worldPt.x(), worldPt.y(), true);
    QWidget::mouseMoveEvent(event);
}

void SvgVectorCanvasWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (m_isPanning && (event->button() == Qt::LeftButton || event->button() == Qt::MiddleButton)) {
        m_isPanning = false;
        unsetCursor();
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void SvgVectorCanvasWidget::mouseDoubleClickEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        fitToVectors();
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

void SvgVectorCanvasWidget::leaveEvent(QEvent* event) {
    emit cursorWorldPositionChanged(0.0, 0.0, false);
    QWidget::leaveEvent(event);
}

} // namespace Presentation
} // namespace MarcSLM
