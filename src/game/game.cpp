#include "game/game.hpp"

#include "engine/camera.hpp"
#include "engine/math/transform.hpp"

#include <iostream>
#include <utility>

namespace game {

std::optional<Game> Game::create(const std::filesystem::path& assetRoot) {
    const auto boxMeshData = engine::loadObj(assetRoot / "models/box.obj");
    const auto floorTileAMeshData = engine::loadObj(assetRoot / "models/floor_tile_a.obj");
    const auto floorTileBMeshData = engine::loadObj(assetRoot / "models/floor_tile_b.obj");
    if (!boxMeshData || !floorTileAMeshData || !floorTileBMeshData) {
        std::cerr << "Failed to load mesh data\n";
        return std::nullopt;
    }
    return Game{engine::Mesh(*boxMeshData), engine::Mesh(*floorTileAMeshData),
                engine::Mesh(*floorTileBMeshData)};
}

void Game::update(float deltaTime, const Input& input) {
    if (state_ == GameState::Running) {
        runTime_ += deltaTime;
        player_.update(deltaTime, input);
        player_.moveForward(kSpeed * deltaTime);
        track_.update(player_.z());
        const math::Vec3 playerPos = player_.position();
        camera_ = engine::Camera{
            .position = math::Vec3(0.0F, 2.5F, playerPos.z + 3.0F),
            .target = math::Vec3(0.0F, 1.1F, playerPos.z - 8.0F),
            .up = math::Vec3(0.0F, 1.0F, 0.0F),
            .zFar = kFarPlane,
        };
    }
    if (state_ == GameState::GameOver && input.restart) {
        restart();
    }
}

void Game::render(engine::Renderer& renderer) const {
    // Render floor tiles
    for (const Chunk& chunk : track_.chunks()) {
        for (int row = 0; row < kTilesPerChunk; ++row) {
            for (int col = 0; col < kTilesPerChunk; ++col) {
                const float x = -5.0F + (static_cast<float>(col) * kTileSize);
                const float z = chunk.zStart + 1.0F + (static_cast<float>(row) * kTileSize);
                const engine::Mesh& floorTileMesh =
                    ((row + col) % 2 == 0) ? floorTileMeshA_ : floorTileMeshB_;
                renderer.submitMesh(floorTileMesh, math::translate(math::Vec3(x, 0.0F, z)));
            }
        }
    }

    // Render player box
    const math::Vec3 s(Player::kSize.x / kBoxMeshSize.x, Player::kSize.y / kBoxMeshSize.y,
                       Player::kSize.z / kBoxMeshSize.z);
    const math::Mat4 playerModelMatrix = math::translate(player_.position()) * math::scale(s);
    renderer.submitMesh(boxMesh_, playerModelMatrix);
}

const Track& Game::track() const noexcept {
    return track_;
}

const Player& Game::player() const noexcept {
    return player_;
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
    player_.reset();
    track_.reset();
    runTime_ = 0.0F;
    state_ = GameState::Running;
}

Game::Game(engine::Mesh boxMesh, engine::Mesh floorTileAMesh, engine::Mesh floorTileBMesh)
    : boxMesh_(std::move(boxMesh)), floorTileMeshA_(std::move(floorTileAMesh)),
      floorTileMeshB_(std::move(floorTileBMesh)) {}

} // namespace game
