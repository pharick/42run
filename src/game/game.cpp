#include "game/game.hpp"

#include "engine/camera.hpp"
#include "engine/math/transform.hpp"

#include <iostream>
#include <utility>

namespace {

constexpr math::Vec3 kBoxMeshSize(0.6F, 0.606F, 0.62F);
constexpr float kTileSize{2.0F};
constexpr int kTilesBehind{3};
constexpr int kTilesAhead{10};

} // namespace

namespace game {

std::optional<Game> Game::create(const std::filesystem::path& assetRoot) {
    const auto boxMeshData = engine::loadObj(assetRoot / "models/box.obj");
    const auto floorTileMeshData = engine::loadObj(assetRoot / "models/floor_tile_a.obj");
    if (!boxMeshData || !floorTileMeshData) {
        std::cerr << "Failed to load mesh data\n";
        return std::nullopt;
    }
    return Game{engine::Mesh(*boxMeshData), engine::Mesh(*floorTileMeshData)};
}

void Game::update(float deltaTime, const Input& input) {
    if (state_ == GameState::Running) {
        runTime_ += deltaTime;
        player_.update(deltaTime, input);
        const math::Vec3 playerPos = player_.position();
        camera_ = engine::Camera{
            .position = math::Vec3(0.0F, 2.5F, playerPos.z + 3.0F),
            .target = math::Vec3(0.0F, 1.1F, playerPos.z - 8.0F),
            .up = math::Vec3(0.0F, 1.0F, 0.0F),
        };
    }
    if (state_ == GameState::GameOver && input.restart) {
        restart();
    }
}

void Game::render(engine::Renderer& renderer) const {
    // Render floor tiles
    for (int lane = Player::kMinLane; lane <= Player::kMaxLane; ++lane) {
        for (int i = -kTilesBehind; i < kTilesAhead; ++i) {
            const float x = static_cast<float>(lane) * kTileSize;
            const float z = -static_cast<float>(i) * kTileSize;
            const math::Mat4 modelMatrix = math::translate(math::Vec3(x, 0.0F, z));
            renderer.submitMesh(floorTileMesh_, modelMatrix);
        }
    }

    // Render player box
    const math::Vec3 s(Player::kSize.x / kBoxMeshSize.x, Player::kSize.y / kBoxMeshSize.y,
                       Player::kSize.z / kBoxMeshSize.z);
    const math::Mat4 playerModelMatrix = math::translate(player_.position()) * math::scale(s);
    renderer.submitMesh(boxMesh_, playerModelMatrix);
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
    runTime_ = 0.0F;
    state_ = GameState::Running;
}

Game::Game(engine::Mesh boxMesh, engine::Mesh floorTileMesh)
    : boxMesh_(std::move(boxMesh)), floorTileMesh_(std::move(floorTileMesh)) {}

} // namespace game
