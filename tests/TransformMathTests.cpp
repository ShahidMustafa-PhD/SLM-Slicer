#include "core/config/JsoncStripper.hpp"
#include "core/scene/TransformMath.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

namespace {

MarcSLM::Scene::Aabb3 computeVertexBounds(const std::vector<MarcSLM::Scene::Vec3>& pts) {
    MarcSLM::Scene::Aabb3 b;
    b.minX = b.minY = b.minZ =  std::numeric_limits<double>::infinity();
    b.maxX = b.maxY = b.maxZ = -std::numeric_limits<double>::infinity();
    for (const auto& p : pts) {
        b.minX = std::min(b.minX, p[0]);
        b.maxX = std::max(b.maxX, p[0]);
        b.minY = std::min(b.minY, p[1]);
        b.maxY = std::max(b.maxY, p[1]);
        b.minZ = std::min(b.minZ, p[2]);
        b.maxZ = std::max(b.maxZ, p[2]);
    }
    return b;
}

bool checkV1OriginParity(double rollDeg, double pitchDeg, double yawDeg) {
    using namespace MarcSLM::Scene;
    const Vec3 rawCenter{3.5, -1.0, 0.5};
    const std::vector<Vec3> vertices{
        {-2.0, -3.0, -1.0},
        {9.0, -2.0, 0.0},
        {-1.0, 4.0, 1.5},
        {7.0, 5.0, 3.0},
        {2.25, 0.75, -0.5}
    };

    PartTransform transform;
    transform.translation = {24.5, -18.2, 3.0};
    transform.rotationQuat = TransformMath::fromExtrinsicXYZDeg(rollDeg, pitchDeg, yawDeg);

    const Mat4 world = TransformMath::toWorldMatrix(transform, rawCenter);
    const DllTransformParams params = TransformMath::toDllParams(transform, rawCenter);
    double maxError = 0.0;
    for (const Vec3& vertex : vertices) {
        const Vec3 visual = TransformMath::transformPoint(world, vertex);
        const Vec3 dll = TransformMath::evaluateDllVertex(params, vertex);
        const Vec3 delta{visual[0] - dll[0], visual[1] - dll[1], visual[2] - dll[2]};
        maxError = std::max(maxError, TransformMath::norm(delta));
    }
    if (maxError >= 1e-10) {
        std::cerr << "V1 transform parity error " << maxError << " mm for angles "
                  << rollDeg << ", " << pitchDeg << ", " << yawDeg << '\n';
        return false;
    }
    return true;
}

bool checkV2ExplicitPlacementParity(double rollDeg,
                                    double pitchDeg,
                                    double yawDeg,
                                    double scale,
                                    double zLift) {
    using namespace MarcSLM::Scene;
    // Asymmetric CAD mesh far from file origin (simulating real exported CAD assembly coords)
    const std::vector<Vec3> rawVertices{
        {120.5, -45.0, 12.2},
        {158.3, -41.2, 14.0},
        {131.0, -12.8, 39.6},
        {149.7, -28.4, 21.5},
        {125.1, -39.9, 11.8},
        {162.0, -10.5, 44.1}
    };
    const Aabb3 rawBounds = computeVertexBounds(rawVertices);
    const Vec3 rawCenter = rawBounds.center();

    PartTransform transform;
    transform.scale = scale;
    transform.zLift = zLift;
    transform.rotationQuat = TransformMath::fromExtrinsicXYZDeg(rollDeg, pitchDeg, yawDeg);
    transform.translation = {-95.25, 48.75, 0.0};

    // Drop part so exact world minZ == zLift
    Mat4 tempWorld = TransformMath::toWorldMatrix(transform, rawCenter);
    std::vector<Vec3> tempWorldPts;
    tempWorldPts.reserve(rawVertices.size());
    for (const auto& v : rawVertices) {
        tempWorldPts.push_back(TransformMath::transformPoint(tempWorld, v));
    }
    const Aabb3 preDropBounds = computeVertexBounds(tempWorldPts);
    transform.translation[2] += (zLift - preDropBounds.minZ);

    // Final GUI world vertices & bounds
    const Mat4 worldMatrix = TransformMath::toWorldMatrix(transform, rawCenter);
    std::vector<Vec3> guiWorldPts;
    guiWorldPts.reserve(rawVertices.size());
    for (const auto& v : rawVertices) {
        guiWorldPts.push_back(TransformMath::transformPoint(worldMatrix, v));
    }
    const Aabb3 exactWorldBounds = computeVertexBounds(guiWorldPts);

    const ExplicitPlacementParams explicitParams =
        TransformMath::toExplicitPlacementParams(transform, exactWorldBounds);

    if (std::abs(explicitParams.zpos - zLift) >= 1e-10) {
        std::cerr << "Expected explicit zpos == zLift (" << zLift << "), got "
                  << explicitParams.zpos << '\n';
        return false;
    }

    const std::vector<Vec3> dllWorldPts = TransformMath::evaluateExplicitPlacementVertices(
        explicitParams, rawVertices.data(), rawVertices.size());

    if (dllWorldPts.size() != guiWorldPts.size()) {
        std::cerr << "Vertex count mismatch in V2 parity check\n";
        return false;
    }

    double maxError = 0.0;
    for (std::size_t i = 0; i < guiWorldPts.size(); ++i) {
        const Vec3 delta{
            guiWorldPts[i][0] - dllWorldPts[i][0],
            guiWorldPts[i][1] - dllWorldPts[i][1],
            guiWorldPts[i][2] - dllWorldPts[i][2]
        };
        maxError = std::max(maxError, TransformMath::norm(delta));
    }
    if (maxError >= 1e-10) {
        std::cerr << "V2 explicit placement parity error " << maxError << " mm for angles "
                  << rollDeg << ", " << pitchDeg << ", " << yawDeg << '\n';
        return false;
    }
    return true;
}

bool checkJsoncStripper() {
    using MarcSLM::Config::JsoncStripper;
    const std::string sample =
        "{\n"
        "  // Core DMLS config\n"
        "  \"layer_thickness\": 0.2, // slice thickness in mm\n"
        "  \"support_type\": \"tree\", /* block comment\n"
        "     spanning lines */\n"
        "  \"url_like\": \"C://Models//part_/*not_comment*/.stl\",\n"
        "  \"escaped_quote\": \"val \\\" // still inside string\",\n"
        "}\n";

    const std::string cleaned = JsoncStripper::stripComments(sample);

    if (cleaned.find("// Core DMLS") != std::string::npos ||
        cleaned.find("// slice") != std::string::npos ||
        cleaned.find("block comment") != std::string::npos) {
        std::cerr << "JsoncStripper failed to remove comments:\n" << cleaned << '\n';
        return false;
    }
    if (cleaned.find("\"C://Models//part_/*not_comment*/.stl\"") == std::string::npos ||
        cleaned.find("\"val \\\" // still inside string\"") == std::string::npos) {
        std::cerr << "JsoncStripper corrupted string literals:\n" << cleaned << '\n';
        return false;
    }
    // Trailing comma before '}' must be stripped
    if (cleaned.find("string\",") != std::string::npos) {
        std::cerr << "JsoncStripper failed to remove trailing comma:\n" << cleaned << '\n';
        return false;
    }
    // Line count must be preserved
    const auto origNewlines = std::count(sample.begin(), sample.end(), '\n');
    const auto cleanNewlines = std::count(cleaned.begin(), cleaned.end(), '\n');
    if (origNewlines != cleanNewlines) {
        std::cerr << "JsoncStripper altered line count (" << origNewlines
                  << " vs " << cleanNewlines << ")\n";
        return false;
    }
    return true;
}

} // namespace

int main() {
    if (!checkV1OriginParity(37.0, -22.0, 115.0) ||
        !checkV1OriginParity(16.0, 90.0, 30.0) ||
        !checkV1OriginParity(-44.0, -90.0, 20.0)) {
        return 1;
    }
    if (!checkV2ExplicitPlacementParity(37.0, -22.0, 115.0, 1.0, 20.0) ||
        !checkV2ExplicitPlacementParity(16.0, 90.0, 30.0, 1.25, 12.5) ||
        !checkV2ExplicitPlacementParity(-44.0, -90.0, 20.0, 0.8, 0.0) ||
        !checkV2ExplicitPlacementParity(0.0, 0.0, 180.0, 1.0, 5.0)) {
        return 1;
    }
    if (!checkJsoncStripper()) {
        return 1;
    }
    return 0;
}
