#include "SvgLayerParser.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace MarcSLM {
namespace Svg {

namespace {

constexpr double kPi = 3.14159265358979323846;

struct Matrix2D {
    double a = 1.0; // m00
    double b = 0.0; // m10
    double c = 0.0; // m01
    double d = 1.0; // m11
    double e = 0.0; // tx
    double f = 0.0; // ty

    Point2D apply(double x, double y) const noexcept {
        return Point2D{a * x + c * y + e, b * x + d * y + f};
    }

    static Matrix2D multiply(const Matrix2D& lhs, const Matrix2D& rhs) noexcept {
        Matrix2D out;
        out.a = lhs.a * rhs.a + lhs.c * rhs.b;
        out.b = lhs.b * rhs.a + lhs.d * rhs.b;
        out.c = lhs.a * rhs.c + lhs.c * rhs.d;
        out.d = lhs.b * rhs.c + lhs.d * rhs.d;
        out.e = lhs.a * rhs.e + lhs.c * rhs.f + lhs.e;
        out.f = lhs.b * rhs.e + lhs.d * rhs.f + lhs.f;
        return out;
    }
};

struct StyleState {
    std::string stroke;
    double strokeWidth = 0.02;
    bool strokeNone = false;
    Matrix2D transform;
    bool skipSubtree = false;
    bool inBuildPlateGroup = false;
};

inline bool isSpaceChar(char ch) noexcept {
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
}

std::string trimLower(const std::string& s) {
    std::size_t start = 0;
    while (start < s.size() && isSpaceChar(s[start])) ++start;
    std::size_t end = s.size();
    while (end > start && isSpaceChar(s[end - 1])) --end;
    std::string out;
    out.reserve(end - start);
    for (std::size_t i = start; i < end; ++i) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(s[i]))));
    }
    return out;
}

std::string trimCopy(const std::string& s) {
    std::size_t start = 0;
    while (start < s.size() && isSpaceChar(s[start])) ++start;
    std::size_t end = s.size();
    while (end > start && isSpaceChar(s[end - 1])) --end;
    return s.substr(start, end - start);
}

bool parseNextNumber(const char*& p, const char* end, double& outVal) noexcept {
    while (p < end && (isSpaceChar(*p) || *p == ',')) {
        ++p;
    }
    if (p >= end) return false;

    char* next = nullptr;
    outVal = std::strtod(p, &next);
    if (next == p) return false;
    p = next;
    return true;
}

double parseDoubleAttr(const std::string& val, double fallback = 0.0) noexcept {
    if (val.empty()) return fallback;
    const char* p = val.c_str();
    char* next = nullptr;
    const double d = std::strtod(p, &next);
    return (next != p) ? d : fallback;
}

Matrix2D parseTransformAttr(const std::string& attr) {
    Matrix2D current;
    const char* p = attr.c_str();
    const char* end = p + attr.size();

    while (p < end) {
        while (p < end && (isSpaceChar(*p) || *p == ',')) ++p;
        if (p >= end) break;

        const char* nameStart = p;
        while (p < end && std::isalpha(static_cast<unsigned char>(*p))) ++p;
        const std::string fn = trimLower(std::string(nameStart, static_cast<std::size_t>(p - nameStart)));

        while (p < end && isSpaceChar(*p)) ++p;
        if (p >= end || *p != '(') break;
        ++p; // skip '('

        double args[6] = {0, 0, 0, 0, 0, 0};
        int argc = 0;
        while (p < end && *p != ')' && argc < 6) {
            double v = 0.0;
            if (!parseNextNumber(p, end, v)) break;
            args[argc++] = v;
            while (p < end && (isSpaceChar(*p) || *p == ',')) ++p;
        }
        while (p < end && *p != ')') ++p;
        if (p < end && *p == ')') ++p;

        Matrix2D local;
        if (fn == "translate" && argc >= 1) {
            local.e = args[0];
            local.f = (argc >= 2) ? args[1] : 0.0;
        } else if (fn == "scale" && argc >= 1) {
            local.a = args[0];
            local.d = (argc >= 2) ? args[1] : args[0];
        } else if (fn == "rotate" && argc >= 1) {
            const double rad = args[0] * (kPi / 180.0);
            const double cs = std::cos(rad);
            const double sn = std::sin(rad);
            if (argc >= 3) {
                const double cx = args[1];
                const double cy = args[2];
                local.a = cs;
                local.b = sn;
                local.c = -sn;
                local.d = cs;
                local.e = cx - cs * cx + sn * cy;
                local.f = cy - sn * cx - cs * cy;
            } else {
                local.a = cs;
                local.b = sn;
                local.c = -sn;
                local.d = cs;
            }
        } else if (fn == "matrix" && argc == 6) {
            local.a = args[0];
            local.b = args[1];
            local.c = args[2];
            local.d = args[3];
            local.e = args[4];
            local.f = args[5];
        }
        current = Matrix2D::multiply(current, local);
    }
    return current;
}

void applyInlineStyle(const std::string& styleStr, StyleState& state) {
    std::size_t pos = 0;
    while (pos < styleStr.size()) {
        std::size_t semi = styleStr.find(';', pos);
        if (semi == std::string::npos) semi = styleStr.size();
        const std::size_t colon = styleStr.find(':', pos);
        if (colon != std::string::npos && colon < semi) {
            const std::string key = trimLower(styleStr.substr(pos, colon - pos));
            const std::string val = trimCopy(styleStr.substr(colon + 1, semi - colon - 1));
            if (key == "stroke") {
                const std::string low = trimLower(val);
                state.strokeNone = (low == "none" || low == "transparent");
                if (!state.strokeNone) {
                    state.stroke = val;
                }
            } else if (key == "stroke-width") {
                state.strokeWidth = parseDoubleAttr(val, state.strokeWidth);
            } else if (key == "display") {
                if (trimLower(val) == "none") {
                    state.skipSubtree = true;
                }
            }
        }
        pos = semi + 1;
    }
}

struct AttrPair {
    std::string name;
    std::string value;
};

void parseAttributes(const char* p, const char* end, std::vector<AttrPair>& outAttrs) {
    outAttrs.clear();
    while (p < end) {
        while (p < end && (isSpaceChar(*p) || *p == '/')) ++p;
        if (p >= end) break;

        const char* nameStart = p;
        while (p < end && !isSpaceChar(*p) && *p != '=' && *p != '/') ++p;
        if (p == nameStart) {
            ++p;
            continue;
        }
        std::string name = trimLower(std::string(nameStart, static_cast<std::size_t>(p - nameStart)));

        while (p < end && isSpaceChar(*p)) ++p;
        std::string value;
        if (p < end && *p == '=') {
            ++p;
            while (p < end && isSpaceChar(*p)) ++p;
            if (p < end && (*p == '"' || *p == '\'')) {
                const char quote = *p++;
                const char* valStart = p;
                while (p < end && *p != quote) ++p;
                value.assign(valStart, static_cast<std::size_t>(p - valStart));
                if (p < end && *p == quote) ++p;
            } else {
                const char* valStart = p;
                while (p < end && !isSpaceChar(*p) && *p != '/') ++p;
                value.assign(valStart, static_cast<std::size_t>(p - valStart));
            }
        }
        outAttrs.push_back(AttrPair{std::move(name), std::move(value)});
    }
}

const std::string* findAttr(const std::vector<AttrPair>& attrs, const char* key) noexcept {
    for (const auto& kv : attrs) {
        if (kv.name == key) return &kv.value;
    }
    return nullptr;
}

void appendCubicBezier(std::vector<Point2D>& pts,
                       const Matrix2D& xf,
                       double x0, double y0,
                       double x1, double y1,
                       double x2, double y2,
                       double x3, double y3) {
    constexpr int kSteps = 12;
    for (int i = 1; i <= kSteps; ++i) {
        const double t = static_cast<double>(i) / static_cast<double>(kSteps);
        const double u = 1.0 - t;
        const double b0 = u * u * u;
        const double b1 = 3.0 * u * u * t;
        const double b2 = 3.0 * u * t * t;
        const double b3 = t * t * t;
        pts.push_back(xf.apply(b0 * x0 + b1 * x1 + b2 * x2 + b3 * x3,
                               b0 * y0 + b1 * y1 + b2 * y2 + b3 * y3));
    }
}

void appendQuadBezier(std::vector<Point2D>& pts,
                      const Matrix2D& xf,
                      double x0, double y0,
                      double x1, double y1,
                      double x2, double y2) {
    constexpr int kSteps = 10;
    for (int i = 1; i <= kSteps; ++i) {
        const double t = static_cast<double>(i) / static_cast<double>(kSteps);
        const double u = 1.0 - t;
        pts.push_back(xf.apply(u * u * x0 + 2.0 * u * t * x1 + t * t * x2,
                               u * u * y0 + 2.0 * u * t * y1 + t * t * y2));
    }
}

void appendSvgArc(std::vector<Point2D>& pts,
                  const Matrix2D& xf,
                  double x1, double y1,
                  double rxIn, double ryIn,
                  double phiDeg,
                  bool largeArc,
                  bool sweep,
                  double x2, double y2) {
    double rx = std::abs(rxIn);
    double ry = std::abs(ryIn);
    if (rx < 1e-9 || ry < 1e-9 || (std::abs(x1 - x2) < 1e-9 && std::abs(y1 - y2) < 1e-9)) {
        pts.push_back(xf.apply(x2, y2));
        return;
    }

    const double phi = phiDeg * (kPi / 180.0);
    const double cosPhi = std::cos(phi);
    const double sinPhi = std::sin(phi);

    const double dx2 = 0.5 * (x1 - x2);
    const double dy2 = 0.5 * (y1 - y2);
    const double x1p = cosPhi * dx2 + sinPhi * dy2;
    const double y1p = -sinPhi * dx2 + cosPhi * dy2;

    const double lambda = (x1p * x1p) / (rx * rx) + (y1p * y1p) / (ry * ry);
    if (lambda > 1.0) {
        const double s = std::sqrt(lambda);
        rx *= s;
        ry *= s;
    }

    const double rx2 = rx * rx;
    const double ry2 = ry * ry;
    const double num = std::max(0.0, rx2 * ry2 - rx2 * y1p * y1p - ry2 * x1p * x1p);
    const double den = std::max(1e-18, rx2 * y1p * y1p + ry2 * x1p * x1p);
    double coef = std::sqrt(num / den);
    if (largeArc == sweep) coef = -coef;

    const double cxp = coef * (rx * y1p / ry);
    const double cyp = coef * (-ry * x1p / rx);

    const double cx = cosPhi * cxp - sinPhi * cyp + 0.5 * (x1 + x2);
    const double cy = sinPhi * cxp + cosPhi * cyp + 0.5 * (y1 + y2);

    auto vecAngle = [](double ux, double uy, double vx, double vy) {
        const double dot = ux * vx + uy * vy;
        const double len = std::sqrt((ux * ux + uy * uy) * (vx * vx + vy * vy));
        const double c = (len > 1e-18) ? std::clamp(dot / len, -1.0, 1.0) : 1.0;
        double ang = std::acos(c);
        if (ux * vy - uy * vx < 0.0) ang = -ang;
        return ang;
    };

    const double vx1 = (x1p - cxp) / rx;
    const double vy1 = (y1p - cyp) / ry;
    const double vx2 = (-x1p - cxp) / rx;
    const double vy2 = (-y1p - cyp) / ry;

    const double theta1 = vecAngle(1.0, 0.0, vx1, vy1);
    double dTheta = vecAngle(vx1, vy1, vx2, vy2);
    if (!sweep && dTheta > 0.0) dTheta -= 2.0 * kPi;
    else if (sweep && dTheta < 0.0) dTheta += 2.0 * kPi;

    const int steps = std::max(4, static_cast<int>(std::ceil(std::abs(dTheta) / (kPi / 12.0))));
    for (int i = 1; i <= steps; ++i) {
        const double th = theta1 + dTheta * (static_cast<double>(i) / static_cast<double>(steps));
        const double px = cosPhi * rx * std::cos(th) - sinPhi * ry * std::sin(th) + cx;
        const double py = sinPhi * rx * std::cos(th) + cosPhi * ry * std::sin(th) + cy;
        pts.push_back(xf.apply(px, py));
    }
}

void parsePathData(const std::string& d,
                   const StyleState& style,
                   ScanVectorGroup group,
                   std::vector<ScanPolyline>& outPolylines) {
    const char* p = d.c_str();
    const char* end = p + d.size();

    ScanPolyline current;
    auto flushCurrent = [&]() {
        if (current.points.size() >= 2) {
            outPolylines.push_back(std::move(current));
        }
        current = ScanPolyline{};
        current.group = group;
        current.strokeWidthMm = style.strokeWidth;
        current.rawStrokeColor = style.stroke;
    };

    current.group = group;
    current.strokeWidthMm = style.strokeWidth;
    current.rawStrokeColor = style.stroke;

    char cmd = 0;
    double curX = 0.0;
    double curY = 0.0;
    double startX = 0.0;
    double startY = 0.0;
    double lastCtrlX = 0.0;
    double lastCtrlY = 0.0;
    char prevCmd = 0;

    auto nextFlag = [&](bool& outFlag) -> bool {
        while (p < end && (isSpaceChar(*p) || *p == ',')) ++p;
        if (p >= end) return false;
        if (*p == '0' || *p == '1') {
            outFlag = (*p == '1');
            ++p;
            return true;
        }
        double v = 0.0;
        if (!parseNextNumber(p, end, v)) return false;
        outFlag = (v != 0.0);
        return true;
    };

    while (p < end) {
        while (p < end && (isSpaceChar(*p) || *p == ',')) ++p;
        if (p >= end) break;

        if (std::isalpha(static_cast<unsigned char>(*p))) {
            cmd = *p++;
        } else if (cmd == 0) {
            break;
        }

        switch (cmd) {
            case 'M':
            case 'm': {
                double x = 0.0;
                double y = 0.0;
                if (!parseNextNumber(p, end, x) || !parseNextNumber(p, end, y)) {
                    p = end;
                    break;
                }
                flushCurrent();
                if (cmd == 'm') {
                    curX += x;
                    curY += y;
                } else {
                    curX = x;
                    curY = y;
                }
                startX = curX;
                startY = curY;
                current.points.push_back(style.transform.apply(curX, curY));
                // SVG 1.1 §8.3.2: subsequent coordinate pairs after M/m are implicit L/l!
                cmd = (cmd == 'm') ? 'l' : 'L';
                prevCmd = 'M';
                break;
            }
            case 'L':
            case 'l': {
                double x = 0.0;
                double y = 0.0;
                if (!parseNextNumber(p, end, x) || !parseNextNumber(p, end, y)) {
                    p = end;
                    break;
                }
                if (cmd == 'l') {
                    curX += x;
                    curY += y;
                } else {
                    curX = x;
                    curY = y;
                }
                current.points.push_back(style.transform.apply(curX, curY));
                prevCmd = cmd;
                break;
            }
            case 'H':
            case 'h': {
                double x = 0.0;
                if (!parseNextNumber(p, end, x)) {
                    p = end;
                    break;
                }
                curX = (cmd == 'h') ? (curX + x) : x;
                current.points.push_back(style.transform.apply(curX, curY));
                prevCmd = cmd;
                break;
            }
            case 'V':
            case 'v': {
                double y = 0.0;
                if (!parseNextNumber(p, end, y)) {
                    p = end;
                    break;
                }
                curY = (cmd == 'v') ? (curY + y) : y;
                current.points.push_back(style.transform.apply(curX, curY));
                prevCmd = cmd;
                break;
            }
            case 'Z':
            case 'z': {
                current.closedExplicitly = true;
                if (!current.points.empty()) {
                    const Point2D sp = style.transform.apply(startX, startY);
                    const Point2D& bk = current.points.back();
                    if (std::hypot(sp.x - bk.x, sp.y - bk.y) > 1e-6) {
                        current.points.push_back(sp);
                    }
                }
                curX = startX;
                curY = startY;
                flushCurrent();
                cmd = 0;
                prevCmd = 'Z';
                break;
            }
            case 'C':
            case 'c': {
                double x1 = 0, y1 = 0, x2 = 0, y2 = 0, x = 0, y = 0;
                if (!parseNextNumber(p, end, x1) || !parseNextNumber(p, end, y1) ||
                    !parseNextNumber(p, end, x2) || !parseNextNumber(p, end, y2) ||
                    !parseNextNumber(p, end, x)  || !parseNextNumber(p, end, y)) {
                    p = end;
                    break;
                }
                if (cmd == 'c') {
                    x1 += curX; y1 += curY;
                    x2 += curX; y2 += curY;
                    x  += curX; y  += curY;
                }
                appendCubicBezier(current.points, style.transform, curX, curY, x1, y1, x2, y2, x, y);
                lastCtrlX = x2;
                lastCtrlY = y2;
                curX = x;
                curY = y;
                prevCmd = cmd;
                break;
            }
            case 'S':
            case 's': {
                double x2 = 0, y2 = 0, x = 0, y = 0;
                if (!parseNextNumber(p, end, x2) || !parseNextNumber(p, end, y2) ||
                    !parseNextNumber(p, end, x)  || !parseNextNumber(p, end, y)) {
                    p = end;
                    break;
                }
                if (cmd == 's') {
                    x2 += curX; y2 += curY;
                    x  += curX; y  += curY;
                }
                const bool reflect = (prevCmd == 'C' || prevCmd == 'c' || prevCmd == 'S' || prevCmd == 's');
                const double x1 = reflect ? (2.0 * curX - lastCtrlX) : curX;
                const double y1 = reflect ? (2.0 * curY - lastCtrlY) : curY;
                appendCubicBezier(current.points, style.transform, curX, curY, x1, y1, x2, y2, x, y);
                lastCtrlX = x2;
                lastCtrlY = y2;
                curX = x;
                curY = y;
                prevCmd = cmd;
                break;
            }
            case 'Q':
            case 'q': {
                double x1 = 0, y1 = 0, x = 0, y = 0;
                if (!parseNextNumber(p, end, x1) || !parseNextNumber(p, end, y1) ||
                    !parseNextNumber(p, end, x)  || !parseNextNumber(p, end, y)) {
                    p = end;
                    break;
                }
                if (cmd == 'q') {
                    x1 += curX; y1 += curY;
                    x  += curX; y  += curY;
                }
                appendQuadBezier(current.points, style.transform, curX, curY, x1, y1, x, y);
                lastCtrlX = x1;
                lastCtrlY = y1;
                curX = x;
                curY = y;
                prevCmd = cmd;
                break;
            }
            case 'T':
            case 't': {
                double x = 0, y = 0;
                if (!parseNextNumber(p, end, x) || !parseNextNumber(p, end, y)) {
                    p = end;
                    break;
                }
                if (cmd == 't') {
                    x += curX; y += curY;
                }
                const bool reflect = (prevCmd == 'Q' || prevCmd == 'q' || prevCmd == 'T' || prevCmd == 't');
                const double x1 = reflect ? (2.0 * curX - lastCtrlX) : curX;
                const double y1 = reflect ? (2.0 * curY - lastCtrlY) : curY;
                appendQuadBezier(current.points, style.transform, curX, curY, x1, y1, x, y);
                lastCtrlX = x1;
                lastCtrlY = y1;
                curX = x;
                curY = y;
                prevCmd = cmd;
                break;
            }
            case 'A':
            case 'a': {
                double rx = 0, ry = 0, rot = 0, x = 0, y = 0;
                bool largeArc = false;
                bool sweep = false;
                if (!parseNextNumber(p, end, rx) || !parseNextNumber(p, end, ry) ||
                    !parseNextNumber(p, end, rot) || !nextFlag(largeArc) || !nextFlag(sweep) ||
                    !parseNextNumber(p, end, x) || !parseNextNumber(p, end, y)) {
                    p = end;
                    break;
                }
                if (cmd == 'a') {
                    x += curX; y += curY;
                }
                appendSvgArc(current.points, style.transform, curX, curY, rx, ry, rot, largeArc, sweep, x, y);
                curX = x;
                curY = y;
                prevCmd = cmd;
                break;
            }
            default:
                p = end;
                break;
        }
    }
    flushCurrent();
}

} // namespace

ScanVectorGroup SvgLayerParser::classifyStrokeColor(const std::string& rawColor) noexcept {
    const std::string c = trimLower(rawColor);
    if (c == "black" || c == "#000" || c == "#000000" || c == "rgb(0,0,0)") {
        return ScanVectorGroup::CoreContourVolume;
    }
    if (c == "maroon" || c == "#800000" || c == "darkred" || c == "#8b0000") {
        return ScanVectorGroup::CoreContourOverhang;
    }
    if (c == "purple" || c == "#800080") {
        return ScanVectorGroup::CoreContourHatch;
    }
    if (c == "green" || c == "#008000") {
        return ScanVectorGroup::CoreNormalHatch;
    }
    if (c == "navy" || c == "#000080" || c == "darkblue") {
        return ScanVectorGroup::SupportContour;
    }
    if (c == "olive" || c == "#808000") {
        return ScanVectorGroup::SupportHatch;
    }
    if (c == "teal" || c == "#008080") {
        return ScanVectorGroup::PointSequence;
    }
    return ScanVectorGroup::Other;
}

bool SvgLayerParser::parseContent(const std::string& svgXml,
                                  SvgLayerData& outData,
                                  std::string* outError,
                                  const SvgParseOptions& options) {
    outData = SvgLayerData{};
    if (svgXml.empty()) {
        if (outError) *outError = "SVG content is empty.";
        return false;
    }

    bool sawSvgRoot = false;
    double rawPlateCx = 0.0;
    double rawPlateCy = 0.0;
    double rawPlateR = 0.0;
    bool foundPlateCircle = false;

    std::vector<StyleState> stack;
    stack.push_back(StyleState{});
    std::vector<AttrPair> attrs;
    attrs.reserve(16);

    const char* p = svgXml.c_str();
    const char* end = p + svgXml.size();

    while (p < end) {
        const char* lt = static_cast<const char*>(std::memchr(p, '<', static_cast<std::size_t>(end - p)));
        if (!lt) break;
        p = lt + 1;
        if (p >= end) break;

        // XML comments: <!-- ... -->
        if (end - p >= 3 && p[0] == '!' && p[1] == '-' && p[2] == '-') {
            p += 3;
            const char* cEnd = std::strstr(p, "-->");
            if (!cEnd) break;
            // Optional explicit Z metadata inside XML comment (e.g. <!-- z=12.40 -->)
            const std::string commentText = trimLower(std::string(p, static_cast<std::size_t>(cEnd - p)));
            const std::size_t zPos = commentText.find("z=");
            if (zPos != std::string::npos) {
                const char* zp = commentText.c_str() + zPos + 2;
                char* zNext = nullptr;
                const double zVal = std::strtod(zp, &zNext);
                if (zNext != zp) {
                    outData.plate.hasExplicitZ = true;
                    outData.plate.explicitZMm = zVal;
                }
            }
            p = cEnd + 3;
            continue;
        }

        // Processing instruction <?...?> or <!DOCTYPE ...>
        if (*p == '?' || *p == '!') {
            while (p < end && *p != '>') ++p;
            if (p < end) ++p;
            continue;
        }

        // Closing tag </tag>
        if (*p == '/') {
            ++p;
            const char* nameStart = p;
            while (p < end && !isSpaceChar(*p) && *p != '>') ++p;
            const std::string closeTag = trimLower(std::string(nameStart, static_cast<std::size_t>(p - nameStart)));
            while (p < end && *p != '>') ++p;
            if (p < end) ++p;

            if ((closeTag == "g" || closeTag == "svg" || closeTag == "marker" ||
                 closeTag == "defs" || closeTag == "clippath" || closeTag == "symbol") &&
                stack.size() > 1) {
                stack.pop_back();
            }
            continue;
        }

        // Opening or self-closing tag
        const char* nameStart = p;
        while (p < end && !isSpaceChar(*p) && *p != '>' && *p != '/') ++p;
        std::string tagName = trimLower(std::string(nameStart, static_cast<std::size_t>(p - nameStart)));
        const std::size_t colonPos = tagName.find(':');
        if (colonPos != std::string::npos) {
            tagName = tagName.substr(colonPos + 1);
        }

        // Scan to closing '>' while honoring quoted attribute strings
        const char* attrStart = p;
        char inQuote = 0;
        while (p < end) {
            const char ch = *p;
            if (inQuote != 0) {
                if (ch == inQuote) inQuote = 0;
            } else {
                if (ch == '"' || ch == '\'') inQuote = ch;
                else if (ch == '>') break;
            }
            ++p;
        }
        const char* attrEnd = p;
        bool selfClosing = false;
        if (attrEnd > attrStart) {
            const char* back = attrEnd - 1;
            while (back > attrStart && isSpaceChar(*back)) --back;
            if (*back == '/') selfClosing = true;
        }
        if (p < end && *p == '>') ++p;

        parseAttributes(attrStart, attrEnd, attrs);

        StyleState elemStyle = stack.back();
        if (const std::string* strokeAttr = findAttr(attrs, "stroke")) {
            const std::string low = trimLower(*strokeAttr);
            elemStyle.strokeNone = (low == "none" || low == "transparent");
            if (!elemStyle.strokeNone) elemStyle.stroke = *strokeAttr;
        }
        if (const std::string* swAttr = findAttr(attrs, "stroke-width")) {
            elemStyle.strokeWidth = parseDoubleAttr(*swAttr, elemStyle.strokeWidth);
        }
        if (const std::string* styleAttr = findAttr(attrs, "style")) {
            applyInlineStyle(*styleAttr, elemStyle);
        }
        if (const std::string* xfAttr = findAttr(attrs, "transform")) {
            elemStyle.transform = Matrix2D::multiply(elemStyle.transform, parseTransformAttr(*xfAttr));
        }

        if (tagName == "svg") {
            sawSvgRoot = true;
            if (const std::string* vbAttr = findAttr(attrs, "viewbox")) {
                const char* vp = vbAttr->c_str();
                const char* vEnd = vp + vbAttr->size();
                double v0 = 0, v1 = 0, v2 = 0, v3 = 0;
                if (parseNextNumber(vp, vEnd, v0) && parseNextNumber(vp, vEnd, v1) &&
                    parseNextNumber(vp, vEnd, v2) && parseNextNumber(vp, vEnd, v3) &&
                    v2 > 0.0 && v3 > 0.0) {
                    outData.plate.viewBoxMinX = v0;
                    outData.plate.viewBoxMinY = v1;
                    outData.plate.viewBoxWidth = v2;
                    outData.plate.viewBoxHeight = v3;
                }
            }
            if (const std::string* dzAttr = findAttr(attrs, "data-z")) {
                outData.plate.hasExplicitZ = true;
                outData.plate.explicitZMm = parseDoubleAttr(*dzAttr, 0.0);
            }
            if (!selfClosing) {
                stack.push_back(elemStyle);
            }
            continue;
        }

        if (tagName == "marker" || tagName == "defs" || tagName == "clippath" || tagName == "symbol") {
            elemStyle.skipSubtree = true;
            if (!selfClosing) {
                stack.push_back(elemStyle);
            }
            continue;
        }

        if (tagName == "g") {
            if (const std::string* idAttr = findAttr(attrs, "id")) {
                const std::string idLow = trimLower(*idAttr);
                if (idLow == "build-plate" || idLow == "build_plate" || idLow == "grid" || idLow == "axes") {
                    elemStyle.inBuildPlateGroup = true;
                    elemStyle.skipSubtree = true;
                } else if (idLow == "legend") {
                    elemStyle.skipSubtree = true;
                }
            }
            if (!selfClosing) {
                stack.push_back(elemStyle);
            }
            continue;
        }

        // Capture build-plate circle calibration before skipping chrome elements
        if (elemStyle.inBuildPlateGroup && tagName == "circle") {
            const double cx = findAttr(attrs, "cx") ? parseDoubleAttr(*findAttr(attrs, "cx")) : 0.0;
            const double cy = findAttr(attrs, "cy") ? parseDoubleAttr(*findAttr(attrs, "cy")) : 0.0;
            const double r  = findAttr(attrs, "r")  ? parseDoubleAttr(*findAttr(attrs, "r"))  : 0.0;
            if (r > rawPlateR && r >= 10.0) {
                const Point2D center = elemStyle.transform.apply(cx, cy);
                rawPlateCx = center.x;
                rawPlateCy = center.y;
                rawPlateR = r;
                foundPlateCircle = true;
            }
            continue;
        }

        if (elemStyle.skipSubtree || elemStyle.strokeNone) {
            continue;
        }

        // Skip full-canvas white background <rect width="100%" height="100%" .../>
        if (tagName == "rect") {
            const std::string* wAttr = findAttr(attrs, "width");
            const std::string* hAttr = findAttr(attrs, "height");
            if ((wAttr && wAttr->find('%') != std::string::npos) ||
                (hAttr && hAttr->find('%') != std::string::npos) ||
                elemStyle.stroke.empty()) {
                continue;
            }
            const double x = findAttr(attrs, "x") ? parseDoubleAttr(*findAttr(attrs, "x")) : 0.0;
            const double y = findAttr(attrs, "y") ? parseDoubleAttr(*findAttr(attrs, "y")) : 0.0;
            const double w = wAttr ? parseDoubleAttr(*wAttr) : 0.0;
            const double h = hAttr ? parseDoubleAttr(*hAttr) : 0.0;
            if (w > 0.0 && h > 0.0) {
                ScanPolyline poly;
                poly.group = classifyStrokeColor(elemStyle.stroke);
                poly.strokeWidthMm = elemStyle.strokeWidth;
                poly.rawStrokeColor = elemStyle.stroke;
                poly.closedExplicitly = true;
                poly.points.push_back(elemStyle.transform.apply(x, y));
                poly.points.push_back(elemStyle.transform.apply(x + w, y));
                poly.points.push_back(elemStyle.transform.apply(x + w, y + h));
                poly.points.push_back(elemStyle.transform.apply(x, y + h));
                poly.points.push_back(elemStyle.transform.apply(x, y));
                outData.polylines.push_back(std::move(poly));
            }
            continue;
        }

        if (tagName == "line") {
            const double x1 = findAttr(attrs, "x1") ? parseDoubleAttr(*findAttr(attrs, "x1")) : 0.0;
            const double y1 = findAttr(attrs, "y1") ? parseDoubleAttr(*findAttr(attrs, "y1")) : 0.0;
            const double x2 = findAttr(attrs, "x2") ? parseDoubleAttr(*findAttr(attrs, "x2")) : 0.0;
            const double y2 = findAttr(attrs, "y2") ? parseDoubleAttr(*findAttr(attrs, "y2")) : 0.0;
            ScanPolyline poly;
            poly.group = classifyStrokeColor(elemStyle.stroke);
            poly.strokeWidthMm = elemStyle.strokeWidth;
            poly.rawStrokeColor = elemStyle.stroke;
            poly.points.reserve(2);
            poly.points.push_back(elemStyle.transform.apply(x1, y1));
            poly.points.push_back(elemStyle.transform.apply(x2, y2));
            outData.polylines.push_back(std::move(poly));
        } else if (tagName == "polyline" || tagName == "polygon") {
            const std::string* ptsAttr = findAttr(attrs, "points");
            if (!ptsAttr) continue;
            ScanPolyline poly;
            poly.group = classifyStrokeColor(elemStyle.stroke);
            poly.strokeWidthMm = elemStyle.strokeWidth;
            poly.rawStrokeColor = elemStyle.stroke;
            poly.closedExplicitly = (tagName == "polygon");

            const char* pp = ptsAttr->c_str();
            const char* pEnd = pp + ptsAttr->size();
            double px = 0.0;
            double py = 0.0;
            while (parseNextNumber(pp, pEnd, px) && parseNextNumber(pp, pEnd, py)) {
                poly.points.push_back(elemStyle.transform.apply(px, py));
            }
            if (poly.closedExplicitly && poly.points.size() >= 3) {
                const Point2D& f = poly.points.front();
                const Point2D& b = poly.points.back();
                if (std::hypot(f.x - b.x, f.y - b.y) > 1e-6) {
                    poly.points.push_back(f);
                }
            }
            if (poly.points.size() >= 2) {
                outData.polylines.push_back(std::move(poly));
            }
        } else if (tagName == "path") {
            const std::string* dAttr = findAttr(attrs, "d");
            if (!dAttr || dAttr->empty()) continue;
            parsePathData(*dAttr, elemStyle, classifyStrokeColor(elemStyle.stroke), outData.polylines);
        } else if (tagName == "circle") {
            const double cx = findAttr(attrs, "cx") ? parseDoubleAttr(*findAttr(attrs, "cx")) : 0.0;
            const double cy = findAttr(attrs, "cy") ? parseDoubleAttr(*findAttr(attrs, "cy")) : 0.0;
            const double r  = findAttr(attrs, "r")  ? parseDoubleAttr(*findAttr(attrs, "r"))  : 0.0;
            if (r > 1e-6) {
                ScanPolyline poly;
                poly.group = classifyStrokeColor(elemStyle.stroke);
                poly.strokeWidthMm = elemStyle.strokeWidth;
                poly.rawStrokeColor = elemStyle.stroke;
                poly.closedExplicitly = true;
                constexpr int kSegs = 32;
                poly.points.reserve(kSegs + 1);
                for (int i = 0; i <= kSegs; ++i) {
                    const double ang = (2.0 * kPi * static_cast<double>(i)) / static_cast<double>(kSegs);
                    poly.points.push_back(elemStyle.transform.apply(cx + r * std::cos(ang), cy + r * std::sin(ang)));
                }
                outData.polylines.push_back(std::move(poly));
            }
        }
    }

    if (!sawSvgRoot) {
        if (outError) *outError = "Invalid SVG document: missing <svg> root element.";
        return false;
    }

    // Calibrate coordinate frame (V2 mm viewBox vs. legacy 10x viewBox)
    double scale = 1.0;
    if (foundPlateCircle && rawPlateR > 400.0) {
        scale = 0.1;
    } else if (!foundPlateCircle && outData.plate.viewBoxWidth > 1000.0) {
        scale = 0.1;
    }

    outData.plate.mmPerSvgUnit = scale;
    outData.plate.hasExplicitPlateCircle = foundPlateCircle;
    if (foundPlateCircle) {
        outData.plate.originSvgX = rawPlateCx;
        outData.plate.originSvgY = rawPlateCy;
        outData.plate.plateRadiusMm = rawPlateR * scale;
    } else {
        outData.plate.originSvgX = outData.plate.viewBoxMinX + 0.5 * outData.plate.viewBoxWidth;
        outData.plate.originSvgY = outData.plate.viewBoxMinY + 0.5 * outData.plate.viewBoxHeight;
        outData.plate.plateRadiusMm = 80.0;
    }

    const double originX = outData.plate.originSvgX;
    const double originY = outData.plate.originSvgY;
    const double ySign = options.flipYToCadUp ? -1.0 : 1.0;

    for (auto& poly : outData.polylines) {
        poly.strokeWidthMm *= scale;
        for (auto& pt : poly.points) {
            pt.x = (pt.x - originX) * scale;
            pt.y = ySign * (pt.y - originY) * scale;
            outData.vectorBoundsMm.expand(pt);
        }
        const std::size_t segs = (poly.points.size() >= 2) ? (poly.points.size() - 1) : 0;
        const auto gIdx = static_cast<std::size_t>(poly.group);
        if (gIdx < kScanVectorGroupCount) {
            outData.groupVectorCounts[gIdx] += segs;
        }
        outData.totalSegmentCount += segs;
    }

    return true;
}

bool SvgLayerParser::parseFile(const std::string& utf8FilePath,
                               SvgLayerData& outData,
                               std::string* outError,
                               const SvgParseOptions& options) {
#ifdef _WIN32
    const std::filesystem::path fsPath = std::filesystem::u8path(utf8FilePath);
    std::ifstream ifs(fsPath, std::ios::binary);
#else
    std::ifstream ifs(utf8FilePath, std::ios::binary);
#endif
    if (!ifs.is_open()) {
        if (outError) *outError = "Unable to open SVG file: " + utf8FilePath;
        return false;
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return parseContent(oss.str(), outData, outError, options);
}

} // namespace Svg
} // namespace MarcSLM
