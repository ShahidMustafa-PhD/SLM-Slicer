#include "OuterPerimeterExtractor.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <unordered_map>

namespace MarcSLM {
namespace Svg {

namespace {

inline double dist2D(const Point2D& a, const Point2D& b) noexcept {
    return std::hypot(a.x - b.x, a.y - b.y);
}

double computePerimeterClosed(const std::vector<Point2D>& ring) noexcept {
    if (ring.size() < 2) return 0.0;
    double sum = 0.0;
    for (std::size_t i = 0; i < ring.size(); ++i) {
        const Point2D& p0 = ring[i];
        const Point2D& p1 = ring[(i + 1) % ring.size()];
        sum += dist2D(p0, p1);
    }
    return sum;
}

double pointToSegmentDistSq(const Point2D& p, const Point2D& a, const Point2D& b) noexcept {
    const double vx = b.x - a.x;
    const double vy = b.y - a.y;
    const double wx = p.x - a.x;
    const double wy = p.y - a.y;
    const double lenSq = vx * vx + vy * vy;
    if (lenSq <= 1e-18) {
        return wx * wx + wy * wy;
    }
    const double t = std::clamp((wx * vx + wy * vy) / lenSq, 0.0, 1.0);
    const double dx = p.x - (a.x + t * vx);
    const double dy = p.y - (a.y + t * vy);
    return dx * dx + dy * dy;
}

void douglasPeuckerRange(const std::vector<Point2D>& pts,
                         std::size_t first,
                         std::size_t last,
                         double tolSq,
                         std::vector<std::uint8_t>& keep) {
    if (last <= first + 1) return;
    double maxDistSq = 0.0;
    std::size_t maxIdx = first;
    for (std::size_t i = first + 1; i < last; ++i) {
        const double dSq = pointToSegmentDistSq(pts[i], pts[first], pts[last]);
        if (dSq > maxDistSq) {
            maxDistSq = dSq;
            maxIdx = i;
        }
    }
    if (maxDistSq > tolSq && maxIdx > first && maxIdx < last) {
        keep[maxIdx] = 1;
        douglasPeuckerRange(pts, first, maxIdx, tolSq, keep);
        douglasPeuckerRange(pts, maxIdx, last, tolSq, keep);
    }
}

std::vector<Point2D> simplifyClosedRing(const std::vector<Point2D>& ring, double tolMm) {
    if (tolMm <= 0.0 || ring.size() <= 6) {
        return ring;
    }
    // Find two farthest-apart anchor vertices so closed-loop simplification is seam-independent
    std::size_t anchorA = 0;
    std::size_t anchorB = ring.size() / 2;
    double bestSq = -1.0;
    const std::size_t step = std::max<std::size_t>(1, ring.size() / 32);
    for (std::size_t i = 0; i < ring.size(); i += step) {
        for (std::size_t j = i + 1; j < ring.size(); j += step) {
            const double dx = ring[i].x - ring[j].x;
            const double dy = ring[i].y - ring[j].y;
            const double dSq = dx * dx + dy * dy;
            if (dSq > bestSq) {
                bestSq = dSq;
                anchorA = i;
                anchorB = j;
            }
        }
    }
    if (anchorA > anchorB) std::swap(anchorA, anchorB);

    // Re-index starting at anchorA and closing back to anchorA
    std::vector<Point2D> unrolled;
    unrolled.reserve(ring.size() + 1);
    std::size_t splitIdx = 0;
    for (std::size_t k = 0; k < ring.size(); ++k) {
        const std::size_t origIdx = (anchorA + k) % ring.size();
        if (origIdx == anchorB) splitIdx = k;
        unrolled.push_back(ring[origIdx]);
    }
    unrolled.push_back(ring[anchorA]);

    std::vector<std::uint8_t> keep(unrolled.size(), 0);
    keep[0] = 1;
    keep[splitIdx] = 1;
    keep[unrolled.size() - 1] = 1;

    const double tolSq = tolMm * tolMm;
    douglasPeuckerRange(unrolled, 0, splitIdx, tolSq, keep);
    douglasPeuckerRange(unrolled, splitIdx, unrolled.size() - 1, tolSq, keep);

    std::vector<Point2D> out;
    out.reserve(unrolled.size());
    for (std::size_t i = 0; i + 1 < unrolled.size(); ++i) {
        if (keep[i]) out.push_back(unrolled[i]);
    }
    return (out.size() >= 3) ? out : ring;
}

struct CellKeyHash {
    std::size_t operator()(std::uint64_t k) const noexcept {
        k ^= k >> 33;
        k *= 0xff51afd7ed558ccdULL;
        k ^= k >> 33;
        k *= 0xc4ceb9fe1a85ec53ULL;
        k ^= k >> 33;
        return static_cast<std::size_t>(k);
    }
};

inline std::uint64_t packCellKey(int gx, int gy) noexcept {
    return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(gx)) << 32) |
           static_cast<std::uint64_t>(static_cast<std::uint32_t>(gy));
}

struct EndpointRef {
    std::size_t segIndex = 0;
    bool isBack = false;
};

void extractPoolLoops(const std::vector<const ScanPolyline*>& candidates,
                      bool isSupportPool,
                      const PerimeterExtractionOptions& options,
                      std::vector<ExtractedLoop2D>& outLoops) {
    if (candidates.empty()) return;

    const double snapTol = std::max(1e-5, options.snapToleranceMm);
    const double dupEps = std::max(1e-7, options.duplicatePointEpsMm);

    std::vector<std::vector<Point2D>> closedRings;
    std::vector<std::vector<Point2D>> openSegs;
    openSegs.reserve(candidates.size());

    for (const ScanPolyline* src : candidates) {
        if (!src || src->points.size() < 2) continue;

        std::vector<Point2D> clean;
        clean.reserve(src->points.size());
        for (const Point2D& pt : src->points) {
            if (clean.empty() || dist2D(clean.back(), pt) > dupEps) {
                clean.push_back(pt);
            }
        }
        if (clean.size() < 2) continue;

        const double endGap = dist2D(clean.front(), clean.back());
        if ((src->closedExplicitly || endGap <= snapTol) && clean.size() >= 3) {
            if (endGap <= snapTol && clean.size() >= 4) {
                clean.pop_back();
            }
            if (clean.size() >= 3) {
                closedRings.push_back(std::move(clean));
            }
        } else {
            openSegs.push_back(std::move(clean));
        }
    }

    // Spatial-hash endpoint chaining for split open contour segments (e.g. black + maroon)
    if (!openSegs.empty()) {
        const double invCell = 1.0 / std::max(snapTol * 2.0, 0.05);
        auto cellCoord = [invCell](double v) -> int {
            return static_cast<int>(std::floor(v * invCell));
        };

        std::unordered_map<std::uint64_t, std::vector<EndpointRef>, CellKeyHash> grid;
        grid.reserve(openSegs.size() * 2);

        for (std::size_t i = 0; i < openSegs.size(); ++i) {
            const Point2D& f = openSegs[i].front();
            const Point2D& b = openSegs[i].back();
            grid[packCellKey(cellCoord(f.x), cellCoord(f.y))].push_back(EndpointRef{i, false});
            grid[packCellKey(cellCoord(b.x), cellCoord(b.y))].push_back(EndpointRef{i, true});
        }

        std::vector<std::uint8_t> used(openSegs.size(), 0);

        auto findClosestUnused = [&](const Point2D& query, EndpointRef& outBest) -> bool {
            const int cx = cellCoord(query.x);
            const int cy = cellCoord(query.y);
            double bestDist = snapTol;
            bool found = false;

            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    const auto it = grid.find(packCellKey(cx + dx, cy + dy));
                    if (it == grid.end()) continue;
                    for (const EndpointRef& ref : it->second) {
                        if (used[ref.segIndex]) continue;
                        const Point2D& candPt = ref.isBack ? openSegs[ref.segIndex].back()
                                                           : openSegs[ref.segIndex].front();
                        const double d = dist2D(query, candPt);
                        if (d <= bestDist) {
                            bestDist = d;
                            outBest = ref;
                            found = true;
                        }
                    }
                }
            }
            return found;
        };

        for (std::size_t seed = 0; seed < openSegs.size(); ++seed) {
            if (used[seed]) continue;
            used[seed] = 1;

            std::deque<Point2D> chain(openSegs[seed].begin(), openSegs[seed].end());
            bool closed = false;

            // Extend forward from chain.back()
            while (true) {
                if (chain.size() >= 4 && dist2D(chain.front(), chain.back()) <= snapTol) {
                    closed = true;
                    break;
                }
                EndpointRef match{};
                if (!findClosestUnused(chain.back(), match)) break;
                used[match.segIndex] = 1;
                const auto& seg = openSegs[match.segIndex];
                if (!match.isBack) {
                    for (std::size_t k = 0; k < seg.size(); ++k) {
                        if (dist2D(chain.back(), seg[k]) > dupEps) {
                            chain.push_back(seg[k]);
                        }
                    }
                } else {
                    for (std::size_t k = seg.size(); k-- > 0;) {
                        if (dist2D(chain.back(), seg[k]) > dupEps) {
                            chain.push_back(seg[k]);
                        }
                    }
                }
            }

            // If still open, also try extending backward from chain.front()
            if (!closed) {
                while (true) {
                    if (chain.size() >= 4 && dist2D(chain.front(), chain.back()) <= snapTol) {
                        closed = true;
                        break;
                    }
                    EndpointRef match{};
                    if (!findClosestUnused(chain.front(), match)) break;
                    used[match.segIndex] = 1;
                    const auto& seg = openSegs[match.segIndex];
                    if (match.isBack) {
                        for (std::size_t k = seg.size(); k-- > 0;) {
                            if (dist2D(chain.front(), seg[k]) > dupEps) {
                                chain.push_front(seg[k]);
                            }
                        }
                    } else {
                        for (std::size_t k = 0; k < seg.size(); ++k) {
                            if (dist2D(chain.front(), seg[k]) > dupEps) {
                                chain.push_front(seg[k]);
                            }
                        }
                    }
                }
            }

            if (closed || (chain.size() >= 4 && dist2D(chain.front(), chain.back()) <= snapTol * 2.0)) {
                if (dist2D(chain.front(), chain.back()) <= snapTol * 2.0 && chain.size() >= 4) {
                    chain.pop_back();
                }
                if (chain.size() >= 3) {
                    closedRings.emplace_back(chain.begin(), chain.end());
                }
            }
        }
    }

    // Build validated ExtractedLoop2D records for this pool
    std::vector<ExtractedLoop2D> poolLoops;
    poolLoops.reserve(closedRings.size());

    for (auto& ring : closedRings) {
        if (ring.size() < 3) continue;
        const double perim = computePerimeterClosed(ring);
        if (perim < options.minLoopPerimeterMm) continue;

        const double signedArea = OuterPerimeterExtractor::computeSignedArea(ring);
        if (std::abs(signedArea) < options.minLoopAreaMm2) continue;

        std::vector<Point2D> simplified = simplifyClosedRing(ring, options.simplifyToleranceMm);
        if (simplified.size() < 3) continue;

        ExtractedLoop2D loop;
        loop.isSupport = isSupportPool;
        loop.signedAreaMm2 = OuterPerimeterExtractor::computeSignedArea(simplified);
        if (std::abs(loop.signedAreaMm2) < options.minLoopAreaMm2) continue;

        for (const Point2D& pt : simplified) {
            loop.bounds.expand(pt);
        }
        loop.points = std::move(simplified);
        poolLoops.push_back(std::move(loop));
    }

    // Sort descending by |area| so any enclosing polygon appears strictly before enclosed loops
    std::sort(poolLoops.begin(), poolLoops.end(),
              [](const ExtractedLoop2D& lhs, const ExtractedLoop2D& rhs) {
                  return std::abs(lhs.signedAreaMm2) > std::abs(rhs.signedAreaMm2);
              });

    // Compute containment depth via AABB pre-filter + point-in-polygon ray casting
    for (std::size_t i = 0; i < poolLoops.size(); ++i) {
        const Point2D probe = poolLoops[i].points.front();
        const double areaI = std::abs(poolLoops[i].signedAreaMm2);
        int depth = 0;
        for (std::size_t j = 0; j < i; ++j) {
            if (std::abs(poolLoops[j].signedAreaMm2) <= areaI * 1.0001) continue;
            if (!poolLoops[j].bounds.containsPoint(probe.x, probe.y)) continue;
            if (OuterPerimeterExtractor::pointInPolygon(probe, poolLoops[j].points)) {
                ++depth;
            }
        }
        poolLoops[i].containmentDepth = depth;
    }

    for (auto& loop : poolLoops) {
        if (options.includeInternalHoles || loop.containmentDepth == 0) {
            outLoops.push_back(std::move(loop));
        }
    }
}

} // namespace

double OuterPerimeterExtractor::computeSignedArea(const std::vector<Point2D>& ring) noexcept {
    if (ring.size() < 3) return 0.0;
    double twiceArea = 0.0;
    for (std::size_t i = 0, n = ring.size(); i < n; ++i) {
        const Point2D& p0 = ring[i];
        const Point2D& p1 = ring[(i + 1) % n];
        twiceArea += (p0.x * p1.y - p1.x * p0.y);
    }
    return 0.5 * twiceArea;
}

bool OuterPerimeterExtractor::pointInPolygon(const Point2D& pt, const std::vector<Point2D>& ring) noexcept {
    bool inside = false;
    const std::size_t n = ring.size();
    if (n < 3) return false;

    for (std::size_t i = 0, j = n - 1; i < n; j = i++) {
        const double xi = ring[i].x;
        const double yi = ring[i].y;
        const double xj = ring[j].x;
        const double yj = ring[j].y;

        const bool straddlesY = ((yi > pt.y) != (yj > pt.y));
        if (straddlesY) {
            const double xIntersect = (xj - xi) * (pt.y - yi) / (yj - yi) + xi;
            if (pt.x < xIntersect) {
                inside = !inside;
            }
        }
    }
    return inside;
}

std::vector<ExtractedLoop2D> OuterPerimeterExtractor::extractLayerLoops(
    const SvgLayerData& layer,
    const PerimeterExtractionOptions& options) {
    std::vector<const ScanPolyline*> partCandidates;
    std::vector<const ScanPolyline*> supportCandidates;
    std::vector<const ScanPolyline*> fallbackOtherCandidates;

    for (const ScanPolyline& poly : layer.polylines) {
        if (poly.points.size() < 2) continue;
        switch (poly.group) {
            case ScanVectorGroup::CoreContourVolume:
            case ScanVectorGroup::CoreContourOverhang:
                partCandidates.push_back(&poly);
                break;
            case ScanVectorGroup::SupportContour:
                if (options.includeSupportContours) {
                    supportCandidates.push_back(&poly);
                }
                break;
            case ScanVectorGroup::Other:
                fallbackOtherCandidates.push_back(&poly);
                break;
            default:
                // Exclude interior hatches (CoreNormalHatch, SupportHatch, CoreContourHatch, PointSequence)
                break;
        }
    }

    std::vector<ExtractedLoop2D> result;
    if (!partCandidates.empty() || !supportCandidates.empty()) {
        extractPoolLoops(partCandidates, false, options, result);
        if (options.includeSupportContours && !supportCandidates.empty()) {
            extractPoolLoops(supportCandidates, true, options, result);
        }
    } else if (!fallbackOtherCandidates.empty()) {
        // Fallback for non-MarcSLM external SVG files whose contours use custom stroke colors
        extractPoolLoops(fallbackOtherCandidates, false, options, result);
    }

    return result;
}

} // namespace Svg
} // namespace MarcSLM
