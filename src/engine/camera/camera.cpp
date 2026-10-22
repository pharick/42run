#include "engine/camera/camera.hpp"

#include <algorithm>
#include <cmath>

namespace engine {

/* Camera */

math::Mat4 Camera::view() const noexcept {
    return math::lookAt(position, target, up);
}

math::Mat4 Camera::projection(float aspect) const noexcept {
    return math::perspective(fovY, aspect, zNear, zFar);
}

math::Mat4 Camera::viewProjection(float aspect) const noexcept {
    return projection(aspect) * view();
}

/* OrbitCamera */

void OrbitCamera::rotate(float deltaYaw, float deltaPitch) noexcept {
    yaw += deltaYaw;

    const float maxPitch = math::radians(89.0F);
    // keep up independent of the view direction
    pitch = std::clamp(pitch + deltaPitch, -maxPitch, maxPitch);
}
void OrbitCamera::zoom(float factor) noexcept {
    distance = std::clamp(distance * factor, minDistance, maxDistance);
}

math::Vec3 OrbitCamera::position() const noexcept {
    const float x = target.x + (distance * std::cos(pitch) * std::sin(yaw));
    const float y = target.y + (distance * std::sin(pitch));
    const float z = target.z + (distance * std::cos(pitch) * std::cos(yaw));
    return math::Vec3{.x = x, .y = y, .z = z};
}

Camera OrbitCamera::camera() const noexcept {
    return Camera{
        .position = position(),
        .target = target,
        .up = math::Vec3{.x = 0.0F, .y = 1.0F, .z = 0.0F},
    };
}

} // namespace engine
