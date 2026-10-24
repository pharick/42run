#include "game/game.hpp"

#include "engine/camera/camera.hpp"
#include "engine/math/transform.hpp"

#include <iostream>
#include <utility>

namespace game {

std::optional<Game> Game::create(const std::filesystem::path& assetRoot) {
    const auto deskMeshData = engine::loadObj(assetRoot / "models/desk.obj");
    if (!deskMeshData) {
        std::cerr << "Failed to load mesh data\n";
        return std::nullopt;
    }
    return Game{engine::Mesh(*deskMeshData)};
}

void Game::update(float deltaTime, const Input& input) {
    if (state_ == GameState::Running) {
        runTime_ += deltaTime;
    }
    if (state_ == GameState::GameOver && input.restart) {
        restart();
    }
}

void Game::render(engine::Renderer& renderer) const {
    constexpr int kDeskColumns{20};
    constexpr int kDeskRows{10};
    constexpr float kDeskSpacing{2.5F};
    constexpr float kXCentering{(kDeskColumns - 1) * 0.5F};
    constexpr float kZCentering{(kDeskRows - 1) * 0.5F};
    constexpr float kRotationSpeed{0.5F}; // radians per second

    for (int i = 0; i < kDeskRows * kDeskColumns; ++i) {
        const int row = i / kDeskColumns;
        const int col = i % kDeskColumns;
        const math::Mat4 modelMatrix =
            math::translate({
                .x = (static_cast<float>(col) - kXCentering) * kDeskSpacing,
                .y = 0.0F,
                .z = (static_cast<float>(row) - kZCentering) * kDeskSpacing,
            }) *
            math::rotateY(runTime_ * kRotationSpeed);
        renderer.submitMesh(deskMesh_, modelMatrix);
    }
}

const engine::Camera& Game::camera() const noexcept {
    return camera_;
}

GameState Game::state() const noexcept {
    return state_;
}

float Game::runTime() const noexcept {
    return runTime_;
}

void Game::endRun() {
    state_ = GameState::GameOver;
}

void Game::restart() {
    state_ = GameState::Running;
    runTime_ = 0.0F;
}

Game::Game(engine::Mesh deskMesh)
    : deskMesh_(std::move(deskMesh)), camera_(engine::OrbitCamera{.distance = 35.0F}.camera()) {}

} // namespace game
