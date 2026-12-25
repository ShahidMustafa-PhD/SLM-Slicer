#ifndef MARCSLM_CORE_SCENE_TRANSFORMMATH_HPP
#define MARCSLM_CORE_SCENE_TRANSFORMMATH_HPP

#include "PartTransform.hpp"
#include <array>
#include <cstddef>
#include <vector>

namespace MarcSLM {
namespace Scene {

/**
 * @brief Pure C++17 deterministic math & Visual-to-DLL Transform Serializer.
 *
 * Zero Qt or VTK dependencies so parity can be tested directly at full precision.
 */
class TransformMath {
public:
    static constexpr double kPi = 3.1415926535897932384626433832795;

    static constexpr double degToRad(double deg) noexcept { return deg * (kPi / 180.0); }
    static constexpr double radToDeg(double rad) noexcept { return rad * (180.0 / kPi); }

    // Vector helpers
    static double dot(const Vec3& a, const Vec3& b) noexcept;
    static Vec3 cross(const Vec3& a, const Vec3& b) noexcept;
    static double norm(const Vec3& v) noexcept;
    static Vec3 normalize(const Vec3& v) noexcept;

    // Quaternion helpers: q = (w, x, y, z)
    static Quat identityQuat() noexcept { return {1.0, 0.0, 0.0, 0.0}; }
    static Quat normalizeQuat(const Quat& q) noexcept;
    static Quat multiplyQuat(const Quat& left, const Quat& right) noexcept;
    static Quat fromAxisAngle(const Vec3& unitAxis, double angleRad) noexcept;
    static Vec3 rotateVector(const Quat& q, const Vec3& v) noexcept;

    // Shortest-arc quaternion rotating unit vector `fromDir` onto `toDir` (used for Lay Flat: n -> (0,0,-1))
    static Quat shortestArcQuat(const Vec3& fromDir, const Vec3& toDir) noexcept;

    // 3x3 row-major rotation matrix from unit quaternion
    static std::array<double, 9> quatToMat3(const Quat& q) noexcept;

    // Extrinsic XYZ Euler angles (roll=X, pitch=Y, yaw=Z): R = Rz(yaw) * Ry(pitch) * Rx(roll)
    static Quat fromExtrinsicXYZRad(double rollRad, double pitchRad, double yawRad) noexcept;
    static Vec3 toExtrinsicXYZRad(const Quat& q) noexcept; // returns {rollRad, pitchRad, yawRad}

    static Quat fromExtrinsicXYZDeg(double rollDeg, double pitchDeg, double yawDeg) noexcept;
    static Vec3 toExtrinsicXYZDeg(const Quat& q) noexcept; // returns {rollDeg, pitchDeg, yawDeg}

    /**
     * @brief Computes the exact row-major 4x4 world matrix for VTK (vtkMatrix4x4::DeepCopy):
     *   M_world * [v; 1] = translation + c0 + scale * R(q) * (v - c0)
     */
    static Mat4 toWorldMatrix(const PartTransform& transform, const Vec3& rawMeshCenter) noexcept;

    /**
     * @brief Applies a 4x4 row-major matrix to a 3D point.
     */
    static Vec3 transformPoint(const Mat4& m, const Vec3& p) noexcept;

    /**
     * @brief Transforms the 8 corners of a raw AABB by M_world to produce an enclosing world AABB.
     * Note: Exact mesh AABB after rotation can also be computed over mesh vertices for tighter bounds.
     */
    static Aabb3 transformAabb(const Aabb3& rawBounds, const Mat4& worldMatrix) noexcept;

    /**
     * @brief Deterministic serializer converting PartTransform + rawMeshCenter to the exact
     *        libmarcapi.dll GuiData parameters (mesh-origin pivot, Extrinsic XYZ radians).
     */
    static DllTransformParams toDllParams(const PartTransform& transform, const Vec3& rawMeshCenter) noexcept;

    /**
     * @brief Evaluates the exact DLL vertex transformation:
     *   v_dll = Rz(yawRad) * Ry(pitchRad) * Rx(rollRad) * (scale * v) + (xpos, ypos, zpos)
     * Used by the automated Visual-to-DLL Transform Parity verification suite.
     */
    static Vec3 evaluateDllVertex(const DllTransformParams& dllParams, const Vec3& rawVertex, double scale = 1.0) noexcept;

    /**
     * @brief Computes V2 pivot-invariant explicit placement parameters from PartTransform
     *        and the exact post-rotation world AABB of the mesh.
     */
    static ExplicitPlacementParams toExplicitPlacementParams(const PartTransform& transform,
                                                             const Aabb3& exactWorldBounds) noexcept;

    /**
     * @brief Evaluates the V2 DLL explicit-placement vertex pipeline over a full vertex set:
     *   1. v1 = Rz(yaw) * Ry(pitch) * Rx(roll) * (scale * v)
     *   2. Compute exact AABB of {v1}
     *   3. Shift {v1} so rotated AABB XY center == (xpos, ypos) and minZ == zpos.
     * Proves zero-approximation, pivot-invariant parity against toWorldMatrix().
     */
    static std::vector<Vec3> evaluateExplicitPlacementVertices(const ExplicitPlacementParams& params,
                                                               const Vec3* rawVertices,
                                                               std::size_t count);
};

} // namespace Scene
} // namespace MarcSLM

#endif // MARCSLM_CORE_SCENE_TRANSFORMMATH_HPP

