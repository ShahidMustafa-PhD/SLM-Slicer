#ifndef MARCSLM_CORE_SVG_SVGLAYERDATA_HPP
#define MARCSLM_CORE_SVG_SVGLAYERDATA_HPP

#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace MarcSLM {
namespace Svg {

struct Point2D {
    double x = 0.0;
    double y = 0.0;
};

struct Aabb2D {
    double minX = std::numeric_limits<double>::infinity();
    double minY = std::numeric_limits<double>::infinity();
    double maxX = -std::numeric_limits<double>::infinity();
    double maxY = -std::numeric_limits<double>::infinity();

    bool isValid() const noexcept {
        return minX <= maxX && minY <= maxY;
    }

    void expand(double x, double y) noexcept {
        if (x < minX) minX = x;
        if (y < minY) minY = y;
        if (x > maxX) maxX = x;
        if (y > maxY) maxY = y;
    }

    void expand(const Point2D& pt) noexcept {
        expand(pt.x, pt.y);
    }

    void expand(const Aabb2D& other) noexcept {
        if (!other.isValid()) return;
        expand(other.minX, other.minY);
        expand(other.maxX, other.maxY);
    }

    bool containsPoint(double x, double y, double eps = 1e-6) const noexcept {
        return isValid() &&
               x >= (minX - eps) && x <= (maxX + eps) &&
               y >= (minY - eps) && y <= (maxY + eps);
    }

    double width() const noexcept { return isValid() ? (maxX - minX) : 0.0; }
    double height() const noexcept { return isValid() ? (maxY - minY) : 0.0; }
};

/**
 * @brief DMLS scan vector classification matching real MarcSLM slicer SVG groups.
 */
enum class ScanVectorGroup : std::uint8_t {
    CoreContourVolume = 0,   // stroke: black   ("Core Contour (Volume)")
    CoreContourOverhang,     // stroke: maroon  ("Core Contour (Overhang)")
    CoreContourHatch,        // stroke: purple  ("Core Contour Hatch")
    CoreNormalHatch,         // stroke: green   ("Core Normal Hatch")
    SupportContour,          // stroke: navy    ("Support Contour (Volume)")
    SupportHatch,            // stroke: olive   ("Support Hatch")
    PointSequence,           // stroke: teal    ("Point Sequence")
    Other                    // Any custom / uncategorized SVG stroke
};

constexpr std::size_t kScanVectorGroupCount = 8;

inline const char* scanVectorGroupDisplayName(ScanVectorGroup group) noexcept {
    switch (group) {
        case ScanVectorGroup::CoreContourVolume:   return "Core Contour (Volume)";
        case ScanVectorGroup::CoreContourOverhang: return "Core Contour (Overhang)";
        case ScanVectorGroup::CoreContourHatch:    return "Core Contour Hatch";
        case ScanVectorGroup::CoreNormalHatch:     return "Core Normal Hatch";
        case ScanVectorGroup::SupportContour:      return "Support Contour (Volume)";
        case ScanVectorGroup::SupportHatch:        return "Support Hatch";
        case ScanVectorGroup::PointSequence:       return "Point Sequence";
        case ScanVectorGroup::Other:               return "Other Vectors";
    }
    return "Other Vectors";
}

struct ScanPolyline {
    ScanVectorGroup group = ScanVectorGroup::Other;
    double strokeWidthMm = 0.02;
    bool closedExplicitly = false;
    std::string rawStrokeColor;
    std::vector<Point2D> points; // Normalized in build-plate mm (X right, Y CAD-up)
};

struct BuildPlateMeta {
    double viewBoxMinX = 0.0;
    double viewBoxMinY = 0.0;
    double viewBoxWidth = 270.0;
    double viewBoxHeight = 230.0;
    double originSvgX = 120.0;
    double originSvgY = 110.0;
    double plateRadiusMm = 80.0;
    double mmPerSvgUnit = 1.0;
    bool hasExplicitPlateCircle = false;
    bool hasExplicitZ = false;
    double explicitZMm = 0.0;
};

struct SvgLayerData {
    BuildPlateMeta plate;
    std::vector<ScanPolyline> polylines;
    Aabb2D vectorBoundsMm;
    std::array<std::size_t, kScanVectorGroupCount> groupVectorCounts{};
    std::size_t totalSegmentCount = 0;

    bool isEmpty() const noexcept { return polylines.empty(); }
};

struct ExtractedLoop2D {
    std::vector<Point2D> points; // Closed ring (last point != first point; implicit closing edge)
    Aabb2D bounds;
    double signedAreaMm2 = 0.0;
    int containmentDepth = 0;    // 0 = outermost island perimeter, 1 = hole, 2+ = nested
    bool isSupport = false;
};

struct WireframeLayer3D {
    int layerIndex = 0;
    double zHeightMm = 0.0;
    std::vector<ExtractedLoop2D> loops;
};

/**
 * @brief Case-insensitive natural numeric string comparator (e.g., "Layer2.svg" < "Layer10.svg").
 */
inline bool naturalLess(const std::string& a, const std::string& b) noexcept {
    std::size_t ia = 0;
    std::size_t ib = 0;
    const std::size_t na = a.size();
    const std::size_t nb = b.size();

    while (ia < na && ib < nb) {
        const unsigned char ca = static_cast<unsigned char>(a[ia]);
        const unsigned char cb = static_cast<unsigned char>(b[ib]);

        if (std::isdigit(ca) && std::isdigit(cb)) {
            // Skip leading zeros while tracking run length for tie-breaking
            std::size_t za = ia;
            while (za < na && a[za] == '0') ++za;
            std::size_t zb = ib;
            while (zb < nb && b[zb] == '0') ++zb;

            std::size_t ea = za;
            while (ea < na && std::isdigit(static_cast<unsigned char>(a[ea]))) ++ea;
            std::size_t eb = zb;
            while (eb < nb && std::isdigit(static_cast<unsigned char>(b[eb]))) ++eb;

            const std::size_t lenA = ea - za;
            const std::size_t lenB = eb - zb;
            if (lenA != lenB) {
                return lenA < lenB;
            }
            for (std::size_t k = 0; k < lenA; ++k) {
                if (a[za + k] != b[zb + k]) {
                    return a[za + k] < b[zb + k];
                }
            }
            // Equal numeric value: fewer leading zeros comes first (e.g. "Layer1" < "Layer01")
            const std::size_t fullLenA = ea - ia;
            const std::size_t fullLenB = eb - ib;
            if (fullLenA != fullLenB) {
                return fullLenA < fullLenB;
            }
            ia = ea;
            ib = eb;
        } else {
            const int la = std::tolower(ca);
            const int lb = std::tolower(cb);
            if (la != lb) {
                return la < lb;
            }
            ++ia;
            ++ib;
        }
    }
    if (ia != na || ib != nb) {
        return (na - ia) < (nb - ib);
    }
    return a < b;
}

/**
 * @brief Extracts the last integer token from a layer filename stem (e.g. "Layer138" -> 138),
 *        or returns fallbackIndex if no digits are present.
 */
inline int extractLayerNumberFromStem(const std::string& stem, int fallbackIndex) noexcept {
    int lastEnd = -1;
    for (int i = static_cast<int>(stem.size()) - 1; i >= 0; --i) {
        if (std::isdigit(static_cast<unsigned char>(stem[static_cast<std::size_t>(i)]))) {
            lastEnd = i;
            break;
        }
    }
    if (lastEnd < 0) return fallbackIndex;

    int start = lastEnd;
    while (start > 0 && std::isdigit(static_cast<unsigned char>(stem[static_cast<std::size_t>(start - 1)]))) {
        --start;
    }
    long long val = 0;
    for (int i = start; i <= lastEnd; ++i) {
        val = val * 10 + (stem[static_cast<std::size_t>(i)] - '0');
        if (val > 100000000LL) return fallbackIndex;
    }
    return static_cast<int>(val);
}

} // namespace Svg
} // namespace MarcSLM

#endif // MARCSLM_CORE_SVG_SVGLAYERDATA_HPP
