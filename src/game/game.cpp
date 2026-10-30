#include "game/game.hpp"

#include "engine/math/transform.hpp"
#include "engine/primitives.hpp"
#include "game/collision.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <utility>

namespace game {

std::optional<Game> Game::create(const std::filesystem::path& assetRoot, std::uint32_t seed) {
    // Initialize the chunk library
    ChunkLibrary chunkLibrary;
    if (!chunkLibrary.loadDirectory(assetRoot / "chunks")) {
        return std::nullopt; // loadDirectory printed the reason
    }
    if (chunkLibrary.withTag("kit").empty()) {
        std::cerr << "game: no chunks with tag 'kit' found in " << (assetRoot / "chunks").string()
                  << "\n";
        return std::nullopt;
    }

    Kit kit;
    if (!kit.load(assetRoot / "kit.txt")) {
        return std::nullopt; // Kit::load printed the reason
    }

    std::optional<MeshRegistry> meshRegistry = MeshRegistry::load(kit, assetRoot);
    if (!meshRegistry) {
        return std::nullopt; // MeshRegistry::load printed the reason
    }

    const int unresolvedAssets = chunkLibrary.resolveAssets(kit, *meshRegistry);
    if (unresolvedAssets > 0) {
        return std::nullopt;
    }

    std::optional<Hud> hud = Hud::load(assetRoot);
    if (!hud) {
        return std::nullopt; // Hud::load printed the reason
    }

    std::optional<MeshId> playerMeshId = meshRegistry->find("box");
    if (!playerMeshId) {
        std::cerr << "game: kit has no asset called 'box' for the player\n";
        return std::nullopt;
    }

    return Game{std::move(*meshRegistry), *playerMeshId, engine::Mesh(engine::unitCube()),
                std::move(chunkLibrary),  seed,          std::move(kit),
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
            player_.setGround(track_.floorAt(player_.z()));
            if (!ghost_ && findHit(playerAabb(player_), nearbyChunks())) {
                endRun();
            }
        }

        const math::Vec3 playerPos = player_.position();
        const float floorY = track_.floorAt(playerPos.z);
        camera_ = engine::Camera{
            .position = math::Vec3(0.0F, floorY + kCameraHeight, playerPos.z + kCameraBack),
            .target = math::Vec3(0.0F, floorY + kLookAtHeight, playerPos.z - kLookAhead),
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
    for (const PlacedChunk& chunk : track_.chunks()) {
        if (chunk.prefab == nullptr) {
            continue;
        }
        for (const Placement& p : chunk.prefab->placements) {
            if (!p.meshId) {
                continue;
            }
            const engine::Mesh& mesh = meshes_.mesh(*p.meshId);
            const math::Vec3 pos(p.position.x, chunk.baseY + p.position.y,
                                 chunk.zEnd() + p.position.z);
            renderer.submitMesh(mesh, math::translate(pos) * math::rotateY(math::radians(p.rotY)) *
                                          math::scale(math::Vec3(p.scale, p.scale, p.scale)));
        }
    }

    // Render player box
    const math::Vec3 s(Player::kSize.x / kBoxMeshSize.x, Player::kSize.y / kBoxMeshSize.y,
                       Player::kSize.z / kBoxMeshSize.z);

    const math::Mat4 playerModelMatrix = math::translate(player_.position()) * math::scale(s);

    renderer.submitMesh(meshes_.mesh(playerMeshId_), playerModelMatrix);

    hud_.drawDistance(renderer, distance());

    if (debugDraw_) {
        const auto wire = [&](const Aabb& box) {
            renderer.submitWireframe(unitCubeMesh_,
                                     math::translate(box.min) * math::scale(box.max - box.min));
        };
        wire(playerAabb(player_));

        for (const PlacedChunk* chunk : nearbyChunks()) {
            if (chunk == nullptr || chunk->prefab == nullptr) {
                continue;
            }
            for (const Placement& p : chunk->prefab->placements) {
                if (p.kitAsset != nullptr && p.kitAsset->collider == ColliderKind::Box) {
                    wire(placementAabb(p, chunk->zEnd(), chunk->baseY));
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

void Game::setGhost(bool ghost) noexcept {
    ghost_ = ghost;
}

bool Game::ghost() const noexcept {
    return ghost_;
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

Game::Game(MeshRegistry meshes, MeshId playerMeshId, engine::Mesh unitCubeMesh,
           ChunkLibrary chunkLibrary, std::uint32_t seed, Kit kit, Hud hud)
    : meshes_(std::move(meshes)), playerMeshId_(playerMeshId),
      unitCubeMesh_(std::move(unitCubeMesh)), kit_(std::move(kit)),
      chunkLibrary_(std::move(chunkLibrary)), chunkPool_(chunkLibrary_.withTag("kit")),
      generator_(chunkPool_, seed, {.startChunks = 3}), hud_(std::move(hud)) {
    startRun(seed);
}

std::array<const PlacedChunk*, 2> Game::nearbyChunks() const noexcept {
    return {
        track_.chunkAt(player_.z()),
        track_.chunkAt(player_.z() - ChunkPrefab::kLength),
    };
}

} // namespace game
