#pragma once

#include "engine/math/mat4.hpp"
#include "engine/math/transform.hpp"
#include "engine/math/vec.hpp"

namespace engine {

struct Camera {
    math::Vec3 position{.x = 0.0F, .y = 2.0F, .z = 6.0F};
    math::Vec3 target{.x = 0.0F, .y = 1.0F, .z = 0.0F};
    math::Vec3 up{.x = 0.0F, .y = 1.0F, .z = 0.0F};
    float fovY{math::radians(50.0F)};
    float zNear{0.1F};
    float zFar{100.0F};

    [[nodiscard]] math::Mat4 view() const noexcept;
    [[nodiscard]] math::Mat4 projection(float aspect) const noexcept;
    [[nodiscard]] math::Mat4 viewProjection(float aspect) const noexcept;
};

struct OrbitCamera {
    math::Vec3 target{.x = 0.0F, .y = 0.4F, .z = 0.0F};
    float distance{4.5F};
    float yaw{math::radians(30.0F)};
    float pitch{math::radians(25.0F)};
    float minDistance{0.5F};
    float maxDistance{50.0F};

    void rotate(float deltaYaw, float deltaPitch) noexcept;
    void zoom(float factor) noexcept;

    [[nodiscard]] math::Vec3 position() const noexcept;
    [[nodiscard]] Camera camera() const noexcept;
};

} // namespace engine
