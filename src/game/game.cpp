#include "game/game.hpp"

#include "engine/math/transform.hpp"
#include "engine/primitives.hpp"
#include "game/collision.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <string_view>
#include <utility>

namespace {

/** Submits each part's mesh with its matrix; `meshIds` and `pose` are indexed alike. */
template <std::size_t N>
void submitParts(engine::Renderer& renderer, const game::MeshRegistry& meshes,
                 const std::array<game::MeshId, N>& meshIds,
                 const std::array<math::Mat4, N>& pose) {
    for (std::size_t i = 0; i < N; ++i) {
        renderer.submitMesh(meshes.mesh(meshIds[i]), pose[i]);
    }
}

void submitItems(engine::Renderer& renderer, const game::MeshRegistry& meshes,
                 const game::CollectibleField& collectibles) {
    for (const game::Collectible& item : collectibles.items()) {
        if (!item.live) {
            continue;
        }
        const math::Mat4 transform = collectibles.transformOf(item);
        renderer.submitMesh(meshes.mesh(collectibles.meshOf(item.kind)), transform);
    }
}

void submitObstacles(engine::Renderer& renderer, const game::MeshRegistry& meshes,
                     const game::ObstacleField& obstacles) {
    for (const game::Obstacle& obstacle : obstacles.items()) {
        if (!obstacle.live) {
            continue;
        }
        const math::Mat4 transform = game::ObstacleField::transformOf(obstacle);
        renderer.submitMesh(meshes.mesh(obstacles.specOf(obstacle).mesh), transform);
    }
}

} // namespace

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

    std::optional<Skeleton> characterSkeleton = Skeleton::fromKit(kit);
    if (!characterSkeleton) {
        std::cerr << (assetRoot / "kit.txt").string()
                  << ": char_torso needs neck, shoulder_l/r and hip_l/r attach lines\n";
        return std::nullopt;
    }

    constexpr std::array<std::string_view, CharacterRig::kPartCount> kCharacterPartAssets{
        "char_torso", "char_head", "char_arm", "char_arm", "char_leg", "char_leg"};
    std::array<MeshId, CharacterRig::kPartCount> characterMeshIds{};
    for (std::size_t i = 0; i < kCharacterPartAssets.size(); ++i) {
        const std::optional<MeshId> id = meshRegistry->find(kCharacterPartAssets[i]);
        if (!id) {
            std::cerr << "game: kit has no asset called '" << kCharacterPartAssets[i]
                      << "' for the character\n";
            return std::nullopt;
        }
        characterMeshIds[i] = *id;
    }

    std::optional<CatSkeleton> catSkeleton = CatSkeleton::fromKit(kit);
    if (!catSkeleton) {
        std::cerr << (assetRoot / "kit.txt").string()
                  << ": cat_body needs neck and tail attach lines\n";
        return std::nullopt;
    }

    constexpr std::array<std::string_view, CompanionRig::kPartCount> kCompanionPartAssets{
        "cat_body", "cat_head", "cat_tail"};
    std::array<MeshId, CompanionRig::kPartCount> companionMeshIds{};
    for (std::size_t i = 0; i < kCompanionPartAssets.size(); ++i) {
        const std::optional<MeshId> id = meshRegistry->find(kCompanionPartAssets[i]);
        if (!id) {
            std::cerr << "game: kit has no asset called '" << kCompanionPartAssets[i]
                      << "' for the companion\n";
            return std::nullopt;
        }
        companionMeshIds[i] = *id;
    }

    std::array<MeshId, kCollectibleKindCount> collectibleMeshIds{};
    for (std::size_t i = 0; i < kCollectibleKindCount; ++i) {
        const std::optional<MeshId> id = meshRegistry->find(kCollectibleAssets[i]);
        if (!id) {
            std::cerr << "game: kit has no asset called '" << kCollectibleAssets[i]
                      << "' for the collectibles\n";
            return std::nullopt;
        }
        collectibleMeshIds[i] = *id;
    }

    CollectibleField collectibles{collectibleMeshIds, seed};

    const PlayerTuning tuning{};

    std::optional<ObstacleField> obstacles =
        ObstacleField::create(kit, *meshRegistry, tuning.maxJumpTop(), seed);
    if (!obstacles) {
        return std::nullopt; // ObstacleField::create printed the reason
    }

    return Game{std::move(*meshRegistry),
                engine::Mesh(engine::unitCube()),
                std::move(chunkLibrary),
                std::move(kit),
                std::move(*hud),
                CharacterRig{*characterSkeleton},
                characterMeshIds,
                CompanionRig{*catSkeleton},
                companionMeshIds,
                collectibles,
                *obstacles,
                seed,
                tuning};
}

void Game::update(float deltaTime, const Input& input) {
    if (state_ == GameState::Running) {
        runTime_ += deltaTime;
        player_.update(deltaTime, input);

        speed_ = difficulty_.speedAt(distance());
        const float advance = speed_ * deltaTime;
        const int steps = std::max(1, static_cast<int>(std::ceil(advance / kMaxStep)));
        for (int i = 0; i < steps && state_ == GameState::Running; ++i) {
            player_.moveForward(advance / static_cast<float>(steps));
            track_.update(player_.z(), generator_);
            obstacles_.fill(track_.chunks(), speed_, difficulty_.progressAt(distance()),
                            difficulty_.densityAt(distance()));
            collectibles_.fill(track_.chunks(), obstacles_);
            player_.setGround(track_.floorAt(player_.z()));
            collectibles_.collect(playerAabb(player_));
            std::optional<Hit> hit = findHit(playerAabb(player_), nearbyChunks());
            const Obstacle* obstacle = obstacles_.hit(playerAabb(player_));
            if (!ghost_ && (hit.has_value() || obstacle != nullptr)) {
                endRun();
            }
        }
        characterRig_.update(deltaTime, advance, player_.state());
        companionRig_.update(deltaTime, advance, player_.x());
        obstacles_.tick(player_.z());
        collectibles_.tick(deltaTime, player_.z());

        const math::Vec3 playerPos = player_.position();
        const float floorY = track_.floorAt(playerPos.z);
        camera_ = engine::Camera{
            .position = math::Vec3(0.0F, floorY + kCameraHeight, playerPos.z + kCameraBack),
            .target = math::Vec3(0.0F, floorY + kLookAtHeight, playerPos.z - kLookAhead),
            .up = math::Vec3(0.0F, 1.0F, 0.0F),
            .zFar = kFarPlane,
        };
    } else if (state_ == GameState::GameOver) {
        // The player is frozen, but the companion still chases the lane and bobs
        companionRig_.update(deltaTime, 0.0F, player_.x());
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

    // Render player
    const math::Vec3 feet = player_.position();
    const std::array<math::Mat4, CharacterRig::kPartCount> pose = characterRig_.pose(feet);
    submitParts(renderer, meshes_, characterMeshIds_, pose);

    // Render companion
    const float companionZ = feet.z + CompanionRig::kOffsetZ;
    const std::array<math::Mat4, CompanionRig::kPartCount> companionPose =
        companionRig_.pose(track_.floorAt(companionZ), companionZ);
    submitParts(renderer, meshes_, companionMeshIds_, companionPose);

    // Render obstacles
    submitObstacles(renderer, meshes_, obstacles_);

    // Render collectibles
    submitItems(renderer, meshes_, collectibles_);
    collectibles_.submitPops(renderer, meshes_);

    // Render HUD
    hud_.drawDistance(renderer, distance());
    hud_.drawScore(renderer, collectibles_.score());

    if (debugDraw_) {
        const auto wire = [&](const Aabb& box) {
            renderer.submitWireframe(unitCubeMesh_,
                                     math::translate(box.min) * math::scale(box.max - box.min));
        };
        wire(playerAabb(player_));

        for (const Obstacle& obstacle : obstacles_.items()) {
            if (!obstacle.live) {
                continue;
            }
            wire(obstacle.box);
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

int Game::score() const noexcept {
    return collectibles_.score();
}

const CollectibleField& Game::collectibles() const noexcept {
    return collectibles_;
}

const ObstacleField& Game::obstacles() const noexcept {
    return obstacles_;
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
    track_.reset(generator_);
    obstacles_.reset(seed);
    obstacles_.fill(track_.chunks(), difficulty_.baseSpeed, difficulty_.progressAt(0.0F),
                    difficulty_.densityAt(0.0F));
    collectibles_.reset(seed);
    collectibles_.fill(track_.chunks(), obstacles_);
    std::cout << "game: seed " << seed << "\n";
    player_.reset();
    characterRig_.reset();
    companionRig_.reset(player_.x());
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

Game::Game(MeshRegistry meshes, engine::Mesh unitCubeMesh, ChunkLibrary chunkLibrary, Kit kit,
           Hud hud, CharacterRig characterRig,
           std::array<MeshId, CharacterRig::kPartCount> characterMeshIds, CompanionRig companionRig,
           std::array<MeshId, CompanionRig::kPartCount> companionMeshIds,
           CollectibleField collectibles, ObstacleField obstacles, std::uint32_t seed,
           PlayerTuning tuning)
    : meshes_(std::move(meshes)), unitCubeMesh_(std::move(unitCubeMesh)),
      chunkLibrary_(std::move(chunkLibrary)), kit_(std::move(kit)), hud_(std::move(hud)),
      characterRig_(characterRig), characterMeshIds_(characterMeshIds), companionRig_(companionRig),
      companionMeshIds_(companionMeshIds), collectibles_(collectibles), obstacles_(obstacles),
      chunkPool_(chunkLibrary_.withTag("kit")), generator_(chunkPool_, seed), player_(tuning) {
    startRun(seed);
}

std::array<const PlacedChunk*, 2> Game::nearbyChunks() const noexcept {
    return {
        track_.chunkAt(player_.z()),
        track_.chunkAt(player_.z() - ChunkPrefab::kLength),
    };
}

} // namespace game
