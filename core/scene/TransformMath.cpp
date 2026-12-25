#include "TransformMath.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace MarcSLM {
namespace Scene {

double TransformMath::dot(const Vec3& a, const Vec3& b) noexcept {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

Vec3 TransformMath::cross(const Vec3& a, const Vec3& b) noexcept {
    return {
        a[1] * b[2] - a[2] * b[1],
        a[2] * b[0] - a[0] * b[2],
        a[0] * b[1] - a[1] * b[0]
    };
}

double TransformMath::norm(const Vec3& v) noexcept {
    return std::sqrt(dot(v, v));
}

Vec3 TransformMath::normalize(const Vec3& v) noexcept {
    const double len = norm(v);
    if (len < 1e-12) {
        return {0.0, 0.0, 0.0};
    }
    return {v[0] / len, v[1] / len, v[2] / len};
}

Quat TransformMath::normalizeQuat(const Quat& q) noexcept {
    const double len = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (len < 1e-12) {
        return identityQuat();
    }
    // Canonicalize hemisphere (w >= 0) for stable numeric display
    const double sign = (q[0] < 0.0) ? -1.0 : 1.0;
    const double inv = sign / len;
    return {q[0] * inv, q[1] * inv, q[2] * inv, q[3] * inv};
}

Quat TransformMath::multiplyQuat(const Quat& p, const Quat& q) noexcept {
    return normalizeQuat({
        p[0] * q[0] - p[1] * q[1] - p[2] * q[2] - p[3] * q[3],
        p[0] * q[1] + p[1] * q[0] + p[2] * q[3] - p[3] * q[2],
        p[0] * q[2] - p[1] * q[3] + p[2] * q[0] + p[3] * q[1],
        p[0] * q[3] + p[1] * q[2] - p[2] * q[1] + p[3] * q[0]
    });
}

Quat TransformMath::fromAxisAngle(const Vec3& axis, double angleRad) noexcept {
    const Vec3 u = normalize(axis);
    const double len = norm(u);
    if (len < 1e-12) {
        return identityQuat();
    }
    const double half = 0.5 * angleRad;
    const double s = std::sin(half);
    return normalizeQuat({std::cos(half), u[0] * s, u[1] * s, u[2] * s});
}

std::array<double, 9> TransformMath::quatToMat3(const Quat& qIn) noexcept {
    const Quat q = normalizeQuat(qIn);
    const double w = q[0], x = q[1], y = q[2], z = q[3];

    const double xx = x * x, yy = y * y, zz = z * z;
    const double xy = x * y, xz = x * z, yz = y * z;
    const double wx = w * x, wy = w * y, wz = w * z;

    return {
        1.0 - 2.0 * (yy + zz), 2.0 * (xy - wz),       2.0 * (xz + wy),
        2.0 * (xy + wz),       1.0 - 2.0 * (xx + zz), 2.0 * (yz - wx),
        2.0 * (xz - wy),       2.0 * (yz + wx),       1.0 - 2.0 * (xx + yy)
    };
}

Vec3 TransformMath::rotateVector(const Quat& q, const Vec3& v) noexcept {
    const auto R = quatToMat3(q);
    return {
        R[0] * v[0] + R[1] * v[1] + R[2] * v[2],
        R[3] * v[0] + R[4] * v[1] + R[5] * v[2],
        R[6] * v[0] + R[7] * v[1] + R[8] * v[2]
    };
}

Quat TransformMath::shortestArcQuat(const Vec3& fromDir, const Vec3& toDir) noexcept {
    const Vec3 u = normalize(fromDir);
    const Vec3 v = normalize(toDir);
    if (norm(u) < 1e-12 || norm(v) < 1e-12) {
        return identityQuat();
    }

    const double d = std::clamp(dot(u, v), -1.0, 1.0);
    if (d > 1.0 - 1e-10) {
        return identityQuat();
    }
    if (d < -1.0 + 1e-10) {
        // 180-degree flip: pick an orthogonal axis
        Vec3 ortho = cross({1.0, 0.0, 0.0}, u);
        if (norm(ortho) < 1e-6) {
            ortho = cross({0.0, 1.0, 0.0}, u);
        }
        return fromAxisAngle(ortho, kPi);
    }

    const Vec3 c = cross(u, v);
    const double s = std::sqrt((1.0 + d) * 2.0);
    const double invS = 1.0 / s;
    return normalizeQuat({0.5 * s, c[0] * invS, c[1] * invS, c[2] * invS});
}

Quat TransformMath::fromExtrinsicXYZRad(double rollRad, double pitchRad, double yawRad) noexcept {
    // Extrinsic XYZ: R = Rz(yaw) * Ry(pitch) * Rx(roll)
    const Quat qx = fromAxisAngle({1.0, 0.0, 0.0}, rollRad);
    const Quat qy = fromAxisAngle({0.0, 1.0, 0.0}, pitchRad);
    const Quat qz = fromAxisAngle({0.0, 0.0, 1.0}, yawRad);
    return multiplyQuat(qz, multiplyQuat(qy, qx));
}

Vec3 TransformMath::toExtrinsicXYZRad(const Quat& q) noexcept {
    // Decompose R = Rz(yaw) * Ry(pitch) * Rx(roll)
    // R = [ cy*cp,  cy*sp*sr - sy*cr,  cy*sp*cr + sy*sr ]
    //     [ sy*cp,  sy*sp*sr + cy*cr,  sy*sp*cr - cy*sr ]
    //     [  -sp ,       cp*sr      ,       cp*cr       ]
    const auto R = quatToMat3(q);
    const double sinPitch = std::clamp(-R[6], -1.0, 1.0);
    const double pitch = std::asin(sinPitch);
    const double cosPitch = std::cos(pitch);

    double roll = 0.0;
    double yaw = 0.0;

    if (std::abs(cosPitch) > 1e-7) {
        roll = std::atan2(R[7], R[8]);
        yaw = std::atan2(R[3], R[0]);
    } else {
        // Gimbal lock: pitch = +/- pi/2 -> set yaw = 0
        yaw = 0.0;
        if (sinPitch >= 0.0) {
            // pitch = +pi/2: R[1] = sin(roll), R[4] = cos(roll)
            roll = std::atan2(R[1], R[4]);
        } else {
            // pitch = -pi/2: R[1] = -sin(roll), R[4] = cos(roll)
            roll = std::atan2(-R[1], R[4]);
        }
    }
    return {roll, pitch, yaw};
}

Quat TransformMath::fromExtrinsicXYZDeg(double rollDeg, double pitchDeg, double yawDeg) noexcept {
    return fromExtrinsicXYZRad(degToRad(rollDeg), degToRad(pitchDeg), degToRad(yawDeg));
}

Vec3 TransformMath::toExtrinsicXYZDeg(const Quat& q) noexcept {
    const Vec3 r = toExtrinsicXYZRad(q);
    auto cleanZero = [](double deg) { return (std::abs(deg) < 1e-7) ? 0.0 : deg; };
    return {cleanZero(radToDeg(r[0])), cleanZero(radToDeg(r[1])), cleanZero(radToDeg(r[2]))};
}

Mat4 TransformMath::toWorldMatrix(const PartTransform& transform, const Vec3& c0) noexcept {
    // v_world = translation + c0 + scale * R * (v - c0)
    //         = (scale * R) * v + (translation + c0 - scale * R * c0)
    const auto R = quatToMat3(transform.rotationQuat);
    const double s = transform.scale;

    const Vec3 rc0 = {
        s * (R[0] * c0[0] + R[1] * c0[1] + R[2] * c0[2]),
        s * (R[3] * c0[0] + R[4] * c0[1] + R[5] * c0[2]),
        s * (R[6] * c0[0] + R[7] * c0[1] + R[8] * c0[2])
    };

    const double tx = transform.translation[0] + c0[0] - rc0[0];
    const double ty = transform.translation[1] + c0[1] - rc0[1];
    const double tz = transform.translation[2] + c0[2] - rc0[2];

    return {
        s * R[0], s * R[1], s * R[2], tx,
        s * R[3], s * R[4], s * R[5], ty,
        s * R[6], s * R[7], s * R[8], tz,
        0.0,      0.0,      0.0,      1.0
    };
}

Vec3 TransformMath::transformPoint(const Mat4& m, const Vec3& p) noexcept {
    return {
        m[0] * p[0] + m[1] * p[1] + m[2]  * p[2] + m[3],
        m[4] * p[0] + m[5] * p[1] + m[6]  * p[2] + m[7],
        m[8] * p[0] + m[9] * p[1] + m[10] * p[2] + m[11]
    };
}

Aabb3 TransformMath::transformAabb(const Aabb3& raw, const Mat4& m) noexcept {
    const std::array<Vec3, 8> corners = {{
        {raw.minX, raw.minY, raw.minZ},
        {raw.minX, raw.minY, raw.maxZ},
        {raw.minX, raw.maxY, raw.minZ},
        {raw.minX, raw.maxY, raw.maxZ},
        {raw.maxX, raw.minY, raw.minZ},
        {raw.maxX, raw.minY, raw.maxZ},
        {raw.maxX, raw.maxY, raw.minZ},
        {raw.maxX, raw.maxY, raw.maxZ}
    }};

    Aabb3 out;
    out.minX = out.minY = out.minZ =  std::numeric_limits<double>::infinity();
    out.maxX = out.maxY = out.maxZ = -std::numeric_limits<double>::infinity();

    for (const auto& c : corners) {
        const Vec3 w = transformPoint(m, c);
        out.minX = std::min(out.minX, w[0]);
        out.maxX = std::max(out.maxX, w[0]);
        out.minY = std::min(out.minY, w[1]);
        out.maxY = std::max(out.maxY, w[1]);
        out.minZ = std::min(out.minZ, w[2]);
        out.maxZ = std::max(out.maxZ, w[2]);
    }
    return out;
}

DllTransformParams TransformMath::toDllParams(const PartTransform& transform, const Vec3& rawMeshCenter) noexcept {
    const Mat4 M = toWorldMatrix(transform, rawMeshCenter);
    const Vec3 eulerRad = toExtrinsicXYZRad(transform.rotationQuat);

    DllTransformParams out;
    out.xpos = M[3];
    out.ypos = M[7];
    out.zpos = M[11];
    out.rollRad = eulerRad[0];
    out.pitchRad = eulerRad[1];
    out.yawRad = eulerRad[2];
    return out;
}

Vec3 TransformMath::evaluateDllVertex(const DllTransformParams& p, const Vec3& v, double scale) noexcept {
    // Replicates MarcAPI::updateModel() + Slic3r::TransformationMatrix::mat_rotation exactly:
    // 1. Scale
    double x = v[0] * scale;
    double y = v[1] * scale;
    double z = v[2] * scale;

    // 2. Rx(roll)
    {
        const double c = std::cos(p.rollRad), s = std::sin(p.rollRad);
        const double ny = c * y - s * z;
        const double nz = s * y + c * z;
        y = ny; z = nz;
    }
    // 3. Ry(pitch)
    {
        const double c = std::cos(p.pitchRad), s = std::sin(p.pitchRad);
        const double nx =  c * x + s * z;
        const double nz = -s * x + c * z;
        x = nx; z = nz;
    }
    // 4. Rz(yaw)
    {
        const double c = std::cos(p.yawRad), s = std::sin(p.yawRad);
        const double nx = c * x - s * y;
        const double ny = s * x + c * y;
        x = nx; y = ny;
    }

    // 5. Translate by (xpos, ypos, zpos)
    return {x + p.xpos, y + p.ypos, z + p.zpos};
}

ExplicitPlacementParams TransformMath::toExplicitPlacementParams(const PartTransform& transform,
                                                                 const Aabb3& exactWorldBounds) noexcept {
    const Vec3 eulerRad = toExtrinsicXYZRad(transform.rotationQuat);
    const Vec3 worldCenter = exactWorldBounds.center();

    ExplicitPlacementParams out;
    out.xpos = worldCenter[0];
    out.ypos = worldCenter[1];
    out.zpos = exactWorldBounds.minZ;
    out.rollRad = eulerRad[0];
    out.pitchRad = eulerRad[1];
    out.yawRad = eulerRad[2];
    out.scale = transform.scale;
    return out;
}

std::vector<Vec3> TransformMath::evaluateExplicitPlacementVertices(const ExplicitPlacementParams& params,
                                                                   const Vec3* rawVertices,
                                                                   std::size_t count) {
    std::vector<Vec3> out;
    if (!rawVertices || count == 0) {
        return out;
    }
    out.resize(count);

    DllTransformParams rotOnly{};
    rotOnly.rollRad = params.rollRad;
    rotOnly.pitchRad = params.pitchRad;
    rotOnly.yawRad = params.yawRad;

    double minX =  std::numeric_limits<double>::infinity();
    double maxX = -std::numeric_limits<double>::infinity();
    double minY =  std::numeric_limits<double>::infinity();
    double maxY = -std::numeric_limits<double>::infinity();
    double minZ =  std::numeric_limits<double>::infinity();

    for (std::size_t i = 0; i < count; ++i) {
        const Vec3 r = evaluateDllVertex(rotOnly, rawVertices[i], params.scale);
        out[i] = r;
        minX = std::min(minX, r[0]);
        maxX = std::max(maxX, r[0]);
        minY = std::min(minY, r[1]);
        maxY = std::max(maxY, r[1]);
        minZ = std::min(minZ, r[2]);
    }

    const double dx = params.xpos - 0.5 * (minX + maxX);
    const double dy = params.ypos - 0.5 * (minY + maxY);
    const double dz = params.zpos - minZ;

    for (Vec3& v : out) {
        v[0] += dx;
        v[1] += dy;
        v[2] += dz;
    }
    return out;
}

} // namespace Scene
} // namespace MarcSLM

