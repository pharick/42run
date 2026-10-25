#include "game/game.hpp"

#include "engine/math/transform.hpp"

#include <iostream>
#include <utility>

namespace game {

std::optional<Game> Game::create(const std::filesystem::path& assetRoot, std::uint32_t seed) {
    // loading meshes
    const auto boxMeshData = engine::loadObj(assetRoot / "models/box.obj");
    const auto floorTileAMeshData = engine::loadObj(assetRoot / "models/floor_tile_a.obj");
    const auto floorTileBMeshData = engine::loadObj(assetRoot / "models/floor_tile_b.obj");
    if (!boxMeshData || !floorTileAMeshData || !floorTileBMeshData) {
        return std::nullopt; // loadObj printed the path and the reason
    }

    // Initialize the chunk library
    ChunkLibrary chunkLibrary;
    if (!chunkLibrary.loadDirectory(assetRoot / "chunks")) {
        return std::nullopt; // loadDirectory printed the path and the reason
    }
    if (chunkLibrary.withTag("cube").empty()) {
        std::cerr << "game: no chunks with tag 'cube' found in " << (assetRoot / "chunks").string()
                  << "\n";
        return std::nullopt;
    }

    return Game{engine::Mesh(*boxMeshData), engine::Mesh(*floorTileAMeshData),
                engine::Mesh(*floorTileBMeshData), std::move(chunkLibrary), seed};
}

void Game::update(float deltaTime, const Input& input) {
    if (state_ == GameState::Running) {
        runTime_ += deltaTime;
        player_.update(deltaTime, input);
        player_.moveForward(kSpeed * deltaTime);
        track_.update(player_.z(), generator_);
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
        if (chunk.data == nullptr) {
            continue;
        }
        for (const Placement& p : chunk.data->placements) {
            const engine::Mesh* mesh = meshFor(p.assetName);
            if (mesh == nullptr) {
                continue;
            }
            const math::Vec3 pos(p.position.x, p.position.y, chunk.zEnd() + p.position.z);
            renderer.submitMesh(*mesh, math::translate(pos) * math::rotateY(math::radians(p.rotY)) *
                                           math::scale(math::Vec3(p.scale, p.scale, p.scale)));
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

std::uint32_t Game::seed() const noexcept {
    return generator_.seed();
}

void Game::endRun() {
    state_ = GameState::GameOver;
}

void Game::restart() {
    const std::uint32_t seed =
        generator_.seed() + 1; // increment the seed to avoid repeating the same run
    generator_.reset(seed);
    track_.reset(generator_);
    std::cout << "game: seed " << seed << "\n";
    player_.reset();
    runTime_ = 0.0F;
    state_ = GameState::Running;
}

Game::Game(engine::Mesh boxMesh, engine::Mesh floorTileAMesh, engine::Mesh floorTileBMesh,
           ChunkLibrary chunkLibrary, std::uint32_t seed)
    : boxMesh_(std::move(boxMesh)), floorTileMeshA_(std::move(floorTileAMesh)),
      floorTileMeshB_(std::move(floorTileBMesh)), chunkLibrary_(std::move(chunkLibrary)),
      chunkPool_(chunkLibrary_.withTag("cube")), generator_(chunkPool_, seed) {
    track_.reset(generator_);
    std::cout << "game: seed " << seed << "\n";
}

const engine::Mesh* Game::meshFor(std::string_view assetName) const noexcept {
    if (assetName == "box") {
        return &boxMesh_;
    }
    if (assetName == "floor_tile_a") {
        return &floorTileMeshA_;
    }
    if (assetName == "floor_tile_b") {
        return &floorTileMeshB_;
    }
    return nullptr;
}

} // namespace game
