#include "core/scene/TransformMath.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <vector>

namespace {

bool checkParity(double rollDeg, double pitchDeg, double yawDeg) {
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
        std::cerr << "Transform parity error " << maxError << " mm for angles "
                  << rollDeg << ", " << pitchDeg << ", " << yawDeg << '\n';
        return false;
    }
    return true;
}

} // namespace

int main() {
    if (!checkParity(37.0, -22.0, 115.0) ||
        !checkParity(16.0, 90.0, 30.0) ||
        !checkParity(-44.0, -90.0, 20.0)) {
        return 1;
    }
    return 0;
}
