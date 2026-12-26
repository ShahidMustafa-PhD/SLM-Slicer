#ifndef MARCSLM_CORE_SVG_OUTERPERIMETEREXTRACTOR_HPP
#define MARCSLM_CORE_SVG_OUTERPERIMETEREXTRACTOR_HPP

#include "SvgLayerData.hpp"

#include <vector>

namespace MarcSLM {
namespace Svg {

struct PerimeterExtractionOptions {
    double snapToleranceMm = 0.05;       // Chains split black + maroon contour endpoints
    double duplicatePointEpsMm = 1e-4;   // Deduplicates consecutive identical vertices
    double minLoopPerimeterMm = 0.20;    // Filters stray sub-vector artifacts
    double minLoopAreaMm2 = 1e-4;        // Filters zero-area degenerate loops
    double simplifyToleranceMm = 0.015;  // Douglas-Peucker tolerance (0.0 = disabled)
    bool includeSupportContours = false; // Default false: clean part silhouette only
    bool includeInternalHoles = false;   // Default false: depth == 0 outer rims only
};

/**
 * @brief Extracts closed 2D outer-perimeter loops from a parsed DMLS layer SVG.
 *
 * Algorithm:
 *  1. Selects CoreContourVolume ("black") + CoreContourOverhang ("maroon") polylines
 *     (and optionally SupportContour "navy" in a separate pool; falls back to Other
 *     closed/chainable contours for untagged external SVGs).
 *  2. Chains split open contour segments via a 2D spatial-hash endpoint matcher.
 *  3. Computes signed Shoelace area & AABB, optionally simplifies collinear vertices,
 *     and computes polygon containment depth via area-sorted AABB + ray-casting.
 *  4. Returns outermost perimeters (depth == 0) across all disconnected islands/parts.
 */
class OuterPerimeterExtractor {
public:
    static std::vector<ExtractedLoop2D> extractLayerLoops(
        const SvgLayerData& layer,
        const PerimeterExtractionOptions& options = PerimeterExtractionOptions{});

    static double computeSignedArea(const std::vector<Point2D>& ring) noexcept;
    static bool pointInPolygon(const Point2D& pt, const std::vector<Point2D>& ring) noexcept;
};

} // namespace Svg
} // namespace MarcSLM

#endif // MARCSLM_CORE_SVG_OUTERPERIMETEREXTRACTOR_HPP
