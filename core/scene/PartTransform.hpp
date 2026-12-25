#ifndef MARCSLM_CORE_SCENE_PARTTRANSFORM_HPP
#define MARCSLM_CORE_SCENE_PARTTRANSFORM_HPP

#include <array>
#include <cmath>
#include <cstdint>

namespace MarcSLM {
namespace Scene {

using PartId = int;
using Vec3 = std::array<double, 3>;
using Quat = std::array<double, 4>;  // Unit quaternion (w, x, y, z)
using Mat4 = std::array<double, 16>; // Row-major 4x4 matrix

struct Aabb3 {
    double minX = 0.0;
    double maxX = 0.0;
    double minY = 0.0;
    double maxY = 0.0;
    double minZ = 0.0;
    double maxZ = 0.0;

    Vec3 center() const noexcept {
        return {(minX + maxX) * 0.5, (minY + maxY) * 0.5, (minZ + maxZ) * 0.5};
    }

    Vec3 size() const noexcept {
        return {maxX - minX, maxY - minY, maxZ - minZ};
    }
};

struct PartValidationFlags {
    bool outOfRadius = false;
    bool aboveMaxHeight = false;
    bool belowBuildPlate = false;
    bool colliding = false;

    bool hasWarning() const noexcept {
        return outOfRadius || aboveMaxHeight || belowBuildPlate || colliding;
    }

    bool operator==(const PartValidationFlags& rhs) const noexcept {
        return outOfRadius == rhs.outOfRadius &&
               aboveMaxHeight == rhs.aboveMaxHeight &&
               belowBuildPlate == rhs.belowBuildPlate &&
               colliding == rhs.colliding;
    }
    bool operator!=(const PartValidationFlags& rhs) const noexcept {
        return !(*this == rhs);
    }
};

/**
 * @brief Canonical spatial state of a part on the build plate (Rule of Zero value type).
 *
 * World transform applied to raw mesh vertices v with raw AABB center c0:
 *   v_world = translation + c0 + scale * R(rotationQuat) * (v - c0)
 */
struct PartTransform {
    Vec3 translation{0.0, 0.0, 0.0};        // World translation offset (mm)
    Quat rotationQuat{1.0, 0.0, 0.0, 0.0};  // Unit quaternion (w, x, y, z)
    double scale = 1.0;                     // Uniform scale factor
    double zLift = 0.0;                     // DMLS sacrificial support elevation above Z=0 (mm)

    bool approximatelyEquals(const PartTransform& other, double eps = 1e-6) const noexcept {
        for (std::size_t i = 0; i < 3; ++i) {
            if (std::abs(translation[i] - other.translation[i]) > eps) {
                return false;
            }
        }
        // Quaternions q and -q encode the same 3D rotation
        const double dot = rotationQuat[0] * other.rotationQuat[0] +
                           rotationQuat[1] * other.rotationQuat[1] +
                           rotationQuat[2] * other.rotationQuat[2] +
                           rotationQuat[3] * other.rotationQuat[3];
        if (1.0 - std::abs(dot) > eps) {
            return false;
        }
        return std::abs(scale - other.scale) <= eps && std::abs(zLift - other.zLift) <= eps;
    }
};

/**
 * @brief Exact serialized transform matching libmarcapi.dll's GuiData C ABI.
 *
 * Inside libmarcapi.dll (MarcAPI::updateModel):
 *   v_dll = Rz(yawRad) * Ry(pitchRad) * Rx(rollRad) * (scale * v) + (xpos, ypos, zpos)
 */
struct DllTransformParams {
    double xpos = 0.0;     // Mesh-origin-equivalent X translation (mm)
    double ypos = 0.0;     // Mesh-origin-equivalent Y translation (mm)
    double zpos = 0.0;     // Mesh-origin-equivalent Z translation (mm)
    double rollRad = 0.0;  // Extrinsic X rotation (radians)
    double pitchRad = 0.0; // Extrinsic Y rotation (radians)
    double yawRad = 0.0;   // Extrinsic Z rotation (radians)
};

/**
 * @brief V2 pivot-invariant explicit build-plate placement parameters matching
 *        MarcModelSpecV2 under MARC_PLACEMENT_GUI_EXPLICIT_XYZ.
 *
 * Contract:
 * - Build-plate XY origin (0, 0) is plate center; Z = 0 is plate top surface.
 * - Rotation R = Rz(yawRad) * Ry(pitchRad) * Rx(rollRad) applied after uniform `scale`.
 * - (xpos, ypos) = post-rotation world AABB XY center (mm).
 * - zpos = post-rotation world AABB minimum Z (mm, >= 0).
 */
struct ExplicitPlacementParams {
    double xpos = 0.0;
    double ypos = 0.0;
    double zpos = 0.0;
    double rollRad = 0.0;
    double pitchRad = 0.0;
    double yawRad = 0.0;
    double scale = 1.0;
};

} // namespace Scene
} // namespace MarcSLM

#endif // MARCSLM_CORE_SCENE_PARTTRANSFORM_HPP

