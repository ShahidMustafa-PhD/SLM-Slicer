#include "core/svg/OuterPerimeterExtractor.hpp"
#include "core/svg/SvgLayerData.hpp"
#include "core/svg/SvgLayerParser.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

int main(int argc, char* argv[]) {
    using namespace MarcSLM::Svg;

    // 1. Natural numeric sorting test
    {
        std::vector<std::string> names = {
            "Layer100.svg", "Layer10.svg", "Layer2.svg", "Layer0.svg", "layer1.svg", "Layer20.svg"
        };
        std::sort(names.begin(), names.end(), naturalLess);
        const std::vector<std::string> expected = {
            "Layer0.svg", "layer1.svg", "Layer2.svg", "Layer10.svg", "Layer20.svg", "Layer100.svg"
        };
        if (names != expected) {
            std::cerr << "Natural numeric sort failed!\n";
            return 1;
        }
        if (extractLayerNumberFromStem("Layer138", -1) != 138 ||
            extractLayerNumberFromStem("part_2_layer_045", -1) != 45) {
            std::cerr << "extractLayerNumberFromStem failed!\n";
            return 1;
        }
    }

    // 2. Real MarcSLM SVG format: chrome exclusion, implicit-L path syntax,
    //    split black + maroon contour chaining, hatch/support filtering, & Y-flip parity
    {
        const std::string marcSvg = R"SVG(<?xml version="1.0" encoding="UTF-8"?>
<svg height="2300" width="2700" viewBox="0 0 270 230" xmlns="http://www.w3.org/2000/svg">
   <rect width="100%" height="100%" fill="white" />
   <marker id="endArrow"><polyline fill="darkblue" points="0,0 10,5 0,10 1,5" /></marker>
   <g id="build-plate">
      <line x1="40.00" y1="110.00" x2="200.00" y2="110.00" stroke="#aaaaaa" stroke-width="0.12" />
      <circle cx="120.00" cy="110.00" r="80.00" style="stroke: #222222; stroke-width: 0.25; fill: none" />
   </g>
   <!-- Split outer rectangle [X_svg: 110..130, Y_svg: 100..120] -> mm [-10..+10, +10..-10] -->
   <path d="M 110.0 100.0  130.0 100.0  130.0 120.0 " style="fill: none; stroke: black; stroke-width: 0.020000" />
   <path d="M 130.0 120.0  110.0 120.0  110.0 100.0 " style="fill: none; stroke: maroon; stroke-width: 0.020000" />
   <!-- Interior hollow hole [X_svg: 116..124, Y_svg: 106..114] -> area 64 mm^2 -->
   <path d="M 116.0 106.0  124.0 106.0  124.0 114.0  116.0 114.0  116.0 106.0 " style="fill: none; stroke: black; stroke-width: 0.020000" />
   <!-- Interior Core Normal Hatch (must be ignored by 2D-to-3D) -->
   <line x1="111.0" y1="105.0" x2="129.0" y2="105.0" style="stroke: green; stroke-width: 0.025000"/>
   <!-- Support Contour pillar outside [X_svg: 140..142, Y_svg: 108..110] -->
   <path d="M 140.0 108.0  142.0 108.0  142.0 110.0  140.0 110.0  140.0 108.0 " style="fill: none; stroke: navy; stroke-width: 0.020000" />
   <g id="legend">
      <rect x="206.00" y="6.00" width="60.00" height="33.40" fill="#f8f9fa" stroke="#333333" />
   </g>
</svg>)SVG";

        SvgLayerData parsed;
        std::string err;
        if (!SvgLayerParser::parseContent(marcSvg, parsed, &err)) {
            std::cerr << "SvgLayerParser failed: " << err << '\n';
            return 1;
        }
        // Must have skipped build-plate, legend, marker, and white background rect -> 5 scan polylines
        if (parsed.polylines.size() != 5) {
            std::cerr << "Expected 5 scan polylines (chrome skipped), got " << parsed.polylines.size() << '\n';
            return 1;
        }
        if (std::abs(parsed.plate.plateRadiusMm - 80.0) > 1e-6 ||
            std::abs(parsed.plate.mmPerSvgUnit - 1.0) > 1e-6) {
            std::cerr << "Build plate calibration mismatch\n";
            return 1;
        }

        // Verify Y-flip orientation parity: Y_svg = 100 (above cy=110) -> Y_mm = +10.0!
        if (std::abs(parsed.polylines[0].points[0].x - (-10.0)) > 1e-6 ||
            std::abs(parsed.polylines[0].points[0].y - (+10.0)) > 1e-6) {
            std::cerr << "SVG to CAD-mm Y-flip normalization mismatch!\n";
            return 1;
        }

        // Default extraction: excludes hole (depth 1) and excludes support contour -> 1 outer loop of area 400 mm^2
        PerimeterExtractionOptions opts;
        opts.simplifyToleranceMm = 0.0;
        const auto outerOnly = OuterPerimeterExtractor::extractLayerLoops(parsed, opts);
        if (outerOnly.size() != 1 || std::abs(std::abs(outerOnly[0].signedAreaMm2) - 400.0) > 1e-3) {
            std::cerr << "Expected 1 outer perimeter of area 400 mm^2, got count=" << outerOnly.size() << '\n';
            return 1;
        }

        // With includeInternalHoles = true -> outer rim + hole = 2 loops
        opts.includeInternalHoles = true;
        const auto withHoles = OuterPerimeterExtractor::extractLayerLoops(parsed, opts);
        if (withHoles.size() != 2) {
            std::cerr << "Expected 2 loops when includeInternalHoles=true, got " << withHoles.size() << '\n';
            return 1;
        }

        // With includeSupportContours = true -> outer rim + support loop = 2 loops (when holes off)
        opts.includeInternalHoles = false;
        opts.includeSupportContours = true;
        const auto withSupports = OuterPerimeterExtractor::extractLayerLoops(parsed, opts);
        if (withSupports.size() != 2 || !withSupports[1].isSupport) {
            std::cerr << "Expected part outer loop + support loop when includeSupportContours=true\n";
            return 1;
        }
    }

    // 3. Multi-island layer with contours emitted as separate <line> segments + legacy 2700x2300 viewBox
    {
        const std::string multiIslandLegacySvg = R"SVG(<?xml version="1.0" encoding="UTF-8"?>
<svg height="2300" width="2700" viewBox="0 0 2700 2300" xmlns="http://www.w3.org/2000/svg">
   <g id="build-plate">
      <circle cx="1200.0" cy="1100.0" r="800.0" stroke="#222222" />
   </g>
   <!-- Island A: 10mm x 10mm square at SVG [1000..1100, 1000..1100] -> mm [-20..-10, +10..0] as 4 separate <line>s -->
   <line x1="1000" y1="1000" x2="1100" y2="1000" stroke="black" stroke-width="0.2" />
   <line x1="1100" y1="1000" x2="1100" y2="1100" stroke="black" stroke-width="0.2" />
   <line x1="1100" y1="1100" x2="1000" y2="1100" stroke="maroon" stroke-width="0.2" />
   <line x1="1000" y1="1100" x2="1000" y2="1000" stroke="maroon" stroke-width="0.2" />
   <!-- Island B: 20mm x 10mm rectangle at SVG [1300..1500, 1000..1100] -> mm [+10..+30, +10..0] -->
   <polygon points="1300,1000 1500,1000 1500,1100 1300,1100" stroke="black" fill="none" />
</svg>)SVG";

        SvgLayerData parsed;
        if (!SvgLayerParser::parseContent(multiIslandLegacySvg, parsed)) {
            std::cerr << "Failed to parse legacy multi-island SVG\n";
            return 1;
        }
        if (std::abs(parsed.plate.mmPerSvgUnit - 0.1) > 1e-9 ||
            std::abs(parsed.plate.plateRadiusMm - 80.0) > 1e-6) {
            std::cerr << "Legacy 0.1 mm/unit auto-calibration failed!\n";
            return 1;
        }

        const auto loops = OuterPerimeterExtractor::extractLayerLoops(parsed);
        if (loops.size() != 2) {
            std::cerr << "Expected both disconnected islands to be preserved, got " << loops.size() << '\n';
            return 1;
        }
        if (std::abs(std::abs(loops[0].signedAreaMm2) - 200.0) > 1e-2 ||
            std::abs(std::abs(loops[1].signedAreaMm2) - 100.0) > 1e-2) {
            std::cerr << "Multi-island extracted loop areas mismatch!\n";
            return 1;
        }
    }

    // Optional CLI smoke check against a live slicer SVG file when passed on command line
    for (int i = 1; i < argc; ++i) {
        SvgLayerData liveData;
        std::string err;
        if (!SvgLayerParser::parseFile(argv[i], liveData, &err)) {
            std::cerr << "Failed to parse live SVG '" << argv[i] << "': " << err << '\n';
            return 1;
        }
        const auto loops = OuterPerimeterExtractor::extractLayerLoops(liveData);
        std::cout << "Verified live SVG '" << argv[i]
                  << "': polylines=" << liveData.polylines.size()
                  << ", segments=" << liveData.totalSegmentCount
                  << ", outerLoops=" << loops.size() << '\n';
    }

    return 0;
}
