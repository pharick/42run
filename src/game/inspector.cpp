#include "game/inspector.hpp"

#include "engine/math/vec.hpp"

namespace game {

void Inspector::toggle(std::span<const PlacedChunk> chunks, float playerZ) noexcept {
    if (active_) {
        active_ = false;
        return;
    }

    // Find the slot that contains the player
    for (std::size_t i = 0; i < chunks.size(); ++i) {
        const auto& chunk = chunks[i];
        if (chunk.contains(playerZ)) {
            slot_ = i;
            aimAt(chunk);
            orbitCamera_.distance = kDistance;
            active_ = true;
            return;
        }
    }
}

void Inspector::leave() noexcept {
    active_ = false;
}

void Inspector::update(const InspectInput& input, std::span<const PlacedChunk> chunks) noexcept {
    if (!active_) {
        return;
    }

    // Step the slot, wrapping around the ring.
    if (input.nextSlot && !chunks.empty()) {
        slot_ = (slot_ + 1) % chunks.size();
        aimAt(chunks[slot_]);
    }

    if (input.toggleWireframe) {
        wireframes_ = !wireframes_;
    }

    orbitCamera_.rotate(input.orbitYaw, input.orbitPitch);
    orbitCamera_.zoom(input.zoom);
}

void Inspector::render(engine::Renderer& renderer, const Aabb& playerBox,
                       const ObstacleField& obstacles) const {
    if (!active_ || !wireframes_) {
        return;
    }

    const auto wire = [&](const Aabb& box) {
        renderer.submitWireframe(unitCubeMesh_,
                                 math::translate(box.min) * math::scale(box.max - box.min));
    };
    wire(playerBox);

    for (const Obstacle& obstacle : obstacles.items()) {
        if (!obstacle.live) {
            continue;
        }
        wire(obstacle.box);
    }
}

bool Inspector::active() const noexcept {
    return active_;
}

bool Inspector::wireframes() const noexcept {
    return wireframes_;
}

std::size_t Inspector::slot() const noexcept {
    return slot_;
}

engine::Camera Inspector::camera(float zFar) const noexcept {
    engine::Camera c = orbitCamera_.camera();
    c.zFar = zFar;
    return c;
}

void Inspector::aimAt(const PlacedChunk& chunk) noexcept {
    const float zMid = (chunk.zStart + chunk.zEnd()) * 0.5F;
    orbitCamera_.target = math::Vec3(0.0F, chunk.baseY + kHeight, zMid);
}

} // namespace game
