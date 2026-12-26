#ifndef MARCSLM_CORE_SVG_SVGLAYERPARSER_HPP
#define MARCSLM_CORE_SVG_SVGLAYERPARSER_HPP

#include "SvgLayerData.hpp"

#include <string>

namespace MarcSLM {
namespace Svg {

struct SvgParseOptions {
    bool flipYToCadUp = true; // Converts SVG top-down Y into right-handed CAD bottom-up Y
};

/**
 * @brief Pure-C++17 zero-DOM streaming parser for MarcSLM DMLS layer SVG files.
 *
 * Handles:
 *  - Current V2 millimeter viewBox ("0 0 270 230") and legacy 0.1-mm viewBox ("0 0 2700 2300")
 *  - Automatic exclusion of <g id="build-plate">, <g id="legend">, <marker>, and canvas <rect>
 *  - Build-plate origin (cx, cy) and radius calibration from <g id="build-plate">
 *  - <path> (including implicit L/l after M/m, H/V/Z, and C/S/Q/T/A curve flattening),
 *    <line>, <polyline>, and <polygon> elements with 2D group/element affine transforms
 *  - DMLS stroke-color scan vector classification
 */
class SvgLayerParser {
public:
    static bool parseContent(const std::string& svgXml,
                             SvgLayerData& outData,
                             std::string* outError = nullptr,
                             const SvgParseOptions& options = SvgParseOptions{});

    static bool parseFile(const std::string& utf8FilePath,
                          SvgLayerData& outData,
                          std::string* outError = nullptr,
                          const SvgParseOptions& options = SvgParseOptions{});

    static ScanVectorGroup classifyStrokeColor(const std::string& rawColor) noexcept;
};

} // namespace Svg
} // namespace MarcSLM

#endif // MARCSLM_CORE_SVG_SVGLAYERPARSER_HPP
