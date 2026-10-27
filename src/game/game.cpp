#include "game/game.hpp"

#include "engine/math/transform.hpp"
#include "engine/obj.hpp"
#include "game/collision.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <utility>

namespace {

engine::MeshData unitCubeMeshData() {
    engine::MeshData data;
    for (std::uint32_t i = 0; i < 8; ++i) { // bit 0 = x, bit 1 = y, bit 2 = z
        const math::Vec3 corner(static_cast<float>(i & 1U), static_cast<float>((i >> 1U) & 1U),
                                static_cast<float>((i >> 2U) & 1U));
        data.vertices.push_back(engine::Vertex{
            .position = corner,
            .normal = math::normalize(corner - math::Vec3(0.5F, 0.5F, 0.5F)),
            .uv = math::Vec2(0.0F, 0.0F),
        });
    }
    // Two triangles per face, counter-clockwise seen from outside (culling is off for lines,
    // but keep the convention).
    data.indices = {0, 2, 3, 0, 3, 1,  // -Z
                    4, 5, 7, 4, 7, 6,  // +Z
                    0, 4, 6, 0, 6, 2,  // -X
                    1, 3, 7, 1, 7, 5,  // +X
                    0, 1, 5, 0, 5, 4,  // -Y
                    2, 6, 7, 2, 7, 3}; // +Y
    data.boundsMin = math::Vec3(0.0F, 0.0F, 0.0F);
    data.boundsMax = math::Vec3(1.0F, 1.0F, 1.0F);
    return data;
}

} // namespace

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

    Kit kit;
    if (!kit.load(assetRoot / "kit.txt")) {
        return std::nullopt; // load printed the path and the reason
    }

    const int unresolvedAssets = chunkLibrary.resolveAssets(kit);
    if (unresolvedAssets > 0) {
        return std::nullopt;
    }

    std::optional<Hud> hud = Hud::load(assetRoot);
    if (!hud) {
        return std::nullopt; // Hud::load printed the path and the reason
    }

    return Game{engine::Mesh(*boxMeshData),
                engine::Mesh(*floorTileAMeshData),
                engine::Mesh(*floorTileBMeshData),
                engine::Mesh(unitCubeMeshData()),
                std::move(chunkLibrary),
                seed,
                std::move(kit),
                std::move(*hud)};
}

void Game::update(float deltaTime, const Input& input) {
    if (state_ == GameState::Running) {
        runTime_ += deltaTime;
        player_.update(deltaTime, input);

        speed_ = difficulty_.speedAt(distance());
        generator_.setEasyShare(difficulty_.easyShareAt(distance()));
        const float advance = speed_ * deltaTime;
        const int steps = std::max(1, static_cast<int>(std::ceil(advance / kMaxStep)));
        for (int i = 0; i < steps && state_ == GameState::Running; ++i) {
            player_.moveForward(advance / static_cast<float>(steps));
            track_.update(player_.z(), generator_);
            if (findHit(playerAabb(player_), nearbyChunks())) {
                endRun();
            }
        }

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
    if (input.toggleDebug) {
        debugDraw_ = !debugDraw_;
    }
}

void Game::render(engine::Renderer& renderer) const {
    renderer.setClearColor(state_ == GameState::Running ? kRunningClearColor : kGameOverClearColor);

    // Render chunk placements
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

    hud_.drawDistance(renderer, distance());

    if (debugDraw_) {
        const auto wire = [&](const Aabb& box) {
            renderer.submitWireframe(unitCubeMesh_,
                                     math::translate(box.min) * math::scale(box.max - box.min));
        };
        wire(playerAabb(player_));

        for (const Chunk* chunk : nearbyChunks()) {
            if (chunk == nullptr || chunk->data == nullptr) {
                continue;
            }
            for (const Placement& p : chunk->data->placements) {
                if (p.kitAsset != nullptr && p.kitAsset->collider == ColliderKind::Box) {
                    wire(placementAabb(p, chunk->zEnd()));
                }
            }
        }
    }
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

float Game::distance() const noexcept {
    return -player_.z();
}

float Game::speed() const noexcept {
    return speed_;
}

std::uint32_t Game::seed() const noexcept {
    return generator_.seed();
}

bool Game::debugDraw() const noexcept {
    return debugDraw_;
}

void Game::startRun(std::uint32_t seed) {
    generator_.reset(seed);
    generator_.setEasyShare(difficulty_.easyShareAt(0.0F));
    track_.reset(generator_);
    std::cout << "game: seed " << seed << "\n";
    player_.reset();
    runTime_ = 0.0F;
    speed_ = difficulty_.baseSpeed;
    state_ = GameState::Running;
}

void Game::endRun() {
    if (state_ == GameState::GameOver) {
        return;
    }
    std::cout << "game: over after " << static_cast<int>(distance()) << " m, seed "
              << generator_.seed() << " (R or Enter to restart)\n";
    state_ = GameState::GameOver;
}

void Game::restart() {
    startRun(generator_.seed() + 1);
}

Game::Game(engine::Mesh boxMesh, engine::Mesh floorTileAMesh, engine::Mesh floorTileBMesh,
           engine::Mesh unitCubeMesh, ChunkLibrary chunkLibrary, std::uint32_t seed, Kit kit,
           Hud hud)
    : boxMesh_(std::move(boxMesh)), floorTileMeshA_(std::move(floorTileAMesh)),
      floorTileMeshB_(std::move(floorTileBMesh)), unitCubeMesh_(std::move(unitCubeMesh)),
      kit_(std::move(kit)), chunkLibrary_(std::move(chunkLibrary)),
      chunkPool_(chunkLibrary_.withTag("cube")), generator_(chunkPool_, seed, {.startChunks = 3}),
      hud_(std::move(hud)) {
    startRun(seed);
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

std::array<const Chunk*, 2> Game::nearbyChunks() const noexcept {
    return {
        track_.chunkAt(player_.z()),
        track_.chunkAt(player_.z() - ChunkData::kLength),
    };
}

} // namespace game
