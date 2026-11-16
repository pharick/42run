#include "game/game.hpp"

#include "engine/math/transform.hpp"
#include "game/obstacles.hpp"
#include "game/screens.hpp"
#include "game/tags.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <string_view>
#include <utility>

namespace game {

namespace {

/** Submits each part's mesh with its matrix; `meshIds` and `pose` are indexed alike. */
template <std::size_t N>
void submitParts(engine::Renderer& renderer, const MeshRegistry& meshes,
                 const std::array<AssetId, N>& meshIds, const std::array<math::Mat4, N>& pose) {
    for (std::size_t i = 0; i < N; ++i) {
        renderer.submitMesh(meshes.mesh(meshIds[i]), pose[i]);
    }
}

/** Submits the live pickups, then the pops of the ones just taken. */
void submitCollectibles(engine::Renderer& renderer, const MeshRegistry& meshes,
                        const CollectibleField& collectibles) {
    for (const Collectible& item : collectibles.items()) {
        if (!item.live) {
            continue;
        }
        const math::Mat4 transform = collectibles.transformOf(item);
        renderer.submitMesh(meshes.mesh(collectibles.meshOf(item.kind)), transform);
    }
    for (const CollectibleField::Pop& pop : collectibles.pops()) {
        renderer.submitMesh(meshes.mesh(pop.mesh), CollectibleField::transformOf(pop));
    }
}

/**
 * Appends the point light of `asset`, if it has one, placed by `model`; drops it when
 * `lights` is full.
 */
void gatherLight(const KitAsset& asset, const math::Mat4& model,
                 std::span<engine::PointLight> lights, std::size_t& count) {
    if (!asset.light || count >= lights.size()) {
        return;
    }
    lights[count++] = {
        .position = math::transformPoint(model, asset.light->offset),
        .color = asset.light->color,
        .radius = asset.light->radius,
    };
}

/** Submits the live obstacles and appends the lights of the ones that carry one. */
void submitObstacles(engine::Renderer& renderer, const MeshRegistry& meshes,
                     const ObstacleField& obstacles, std::span<engine::PointLight> lights,
                     std::size_t& count) {
    for (const Obstacle& obstacle : obstacles.items()) {
        if (!obstacle.live) {
            continue;
        }
        const math::Mat4 transform = ObstacleField::transformOf(obstacle);
        renderer.submitMesh(meshes.mesh(obstacles.specOf(obstacle).asset->index), transform);
        gatherLight(*obstacles.specOf(obstacle).asset, transform, lights, count);
    }
}

} // namespace

std::optional<Game> Game::create(const std::filesystem::path& assetRoot, std::uint32_t seed) {
    const std::optional<GameTuning> tuning = loadTuning(assetRoot / "tuning.txt");
    if (!tuning) {
        return std::nullopt; // loadTuning printed the reason
    }
    return create(assetRoot, seed, *tuning);
}

std::optional<Game> Game::create(const std::filesystem::path& assetRoot, std::uint32_t seed,
                                 const GameTuning& tuning) {
    // Initialize the chunk library. It is moved into the Game at the end, as the kit is: a
    // move keeps the prefabs where the pool, the generator and the track point.
    std::optional<ChunkLibrary> loadedChunks = ChunkLibrary::loadDirectory(assetRoot / "chunks");
    if (!loadedChunks) {
        return std::nullopt; // loadDirectory printed the reason
    }
    ChunkLibrary& chunkLibrary = *loadedChunks;
    if (chunkLibrary.withTag(kKitTag).empty()) {
        std::cerr << "game: no chunks with tag 'kit' found in " << (assetRoot / "chunks").string()
                  << "\n";
        return std::nullopt;
    }

    std::optional<Kit> loadedKit = Kit::load(assetRoot / "kit.txt");
    if (!loadedKit) {
        return std::nullopt; // Kit::load printed the reason
    }
    // Moved into the Game at the end: a move keeps the KitAsset records where the placements
    // and the obstacle specs point.
    Kit& kit = *loadedKit;

    std::optional<MeshRegistry> meshRegistry = MeshRegistry::load(kit, assetRoot);
    if (!meshRegistry) {
        return std::nullopt; // MeshRegistry::load printed the reason
    }

    const int unresolvedAssets = chunkLibrary.resolveAssets(kit);
    if (unresolvedAssets > 0) {
        return std::nullopt;
    }

    const std::optional<CharacterRig> characterRig = CharacterRig::create(kit);
    if (!characterRig) {
        return std::nullopt; // CharacterRig::create printed the reason
    }

    const std::optional<CompanionRig> companionRig = CompanionRig::create(kit);
    if (!companionRig) {
        return std::nullopt; // CompanionRig::create printed the reason
    }

    const std::optional<CollectibleField> collectibles = CollectibleField::create(kit, seed);
    if (!collectibles) {
        return std::nullopt; // CollectibleField::create printed the reason
    }

    const std::optional<ObstacleField> obstacles =
        ObstacleField::create(kit, tuning.spawn, tuning.player.maxJumpTop(), seed);
    if (!obstacles) {
        return std::nullopt; // ObstacleField::create printed the reason
    }

    std::optional<engine::Font> font = engine::Font::load(assetRoot / "fonts/ui.txt");
    if (!font) {
        return std::nullopt; // engine::Font::load printed the reason
    }

    return Game{std::move(*meshRegistry),
                std::move(chunkLibrary),
                std::move(kit),
                *characterRig,
                *companionRig,
                *collectibles,
                *obstacles,
                *font,
                seed,
                tuning};
}

void Game::applyTuning(const GameTuning& tuning) {
    player_.setTuning(tuning.player);
    generator_.setTuning(tuning.generator);
    obstacles_.setTuning(tuning.spawn);
    obstacles_.setMaxJumpTop(tuning.player.maxJumpTop());
    difficultyTuning_ = tuning.difficulty;
    skyTuning_ = tuning.sky;
    lightTuning_ = tuning.light;
}

void Game::update(float deltaTime, const Input& input) {
    settleBlend(); // before anything moves: what render() blends from

    if (input.toggleInspect) {
        inspector_.toggle(track_.chunks(), player_.z());
    }

    if (inspector_.active()) {
        if (input.menu.resume) {
            inspector_.leave(); // Escape goes one level up: out of the walk, the state as it was
            return;
        }
        inspector_.update(input.inspect, track_.chunks());
        return;
    }

    // One state per step: the press that starts or resumes a run is not also its first jump.
    switch (state_) {
    case GameState::Menu: {
        companionRig_.update(deltaTime, {.playerX = player_.x(), .sit = true});
        if (input.menu.confirm) {
            state_ = GameState::Running;
        } else if (input.menu.back) {
            quitRequested_ = true;
        }
    } break;
    case GameState::Running: {
        if (input.play.pause) {
            state_ = GameState::Paused;
        } else {
            advanceRun(deltaTime, input.play);
        }
    } break;
    case GameState::Paused: {
        // Space, or Escape again: the key that paused the run also takes it back.
        if (input.menu.confirm || input.menu.resume) {
            state_ = GameState::Running;
        } else if (input.menu.back) {
            quitRequested_ = true; // Q closes the game from every screen
        }
    } break;
    case GameState::GameOver: {
        // The run is over and the scene lives on. A crash in the air comes down, the runner
        // falls back onto its seat and breathes, and the companion stops beside it and sits.
        player_.fall(deltaTime);
        characterRig_.update(deltaTime, {.state = player_.state(), .crashed = true});
        companionRig_.update(deltaTime, {.playerX = player_.x(), .sit = true});
        if (input.menu.confirm) {
            restart();
        } else if (input.menu.back) {
            quitRequested_ = true;
        }
    } break;
    }
}

void Game::render(engine::Renderer& renderer, float alpha) const {
    const SkyState sky = skyAt(timeOfDay_);
    applyAtmosphere(renderer, sky);

    // The chunks and the obstacles both add lights; the nearest are picked once both have.
    FrameLights lights;
    submitChunks(renderer, sky.outside, lights);
    submitObstacles(renderer, meshes_, obstacles_, lights.lights, lights.count);
    applyLights(renderer, lights);

    submitActors(renderer, alpha);
    submitCollectibles(renderer, meshes_, collectibles_);

    drawInterface(renderer);
    inspector_.render(renderer, player_.box(), obstacles_);
}

const Track& Game::track() const noexcept {
    return track_;
}

const Player& Game::player() const noexcept {
    return player_;
}

engine::Camera Game::camera(float alpha) const noexcept {
    if (inspector_.active()) {
        return inspector_.camera(kFarPlane);
    }
    engine::Camera blended = camera_;
    blended.position = math::lerp(previousCamera_.position, camera_.position, alpha);
    blended.target = math::lerp(previousCamera_.target, camera_.target, alpha);
    return blended;
}

GameState Game::state() const noexcept {
    return state_;
}

float Game::runTime() const noexcept {
    return runTime_;
}

float Game::distance() const noexcept {
    return rebasedMeters_ - player_.z();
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

const Inspector& Game::inspector() const noexcept {
    return inspector_;
}

void Game::setGhost(bool ghost) noexcept {
    ghost_ = ghost;
}

bool Game::ghost() const noexcept {
    return ghost_;
}

void Game::startRun(std::uint32_t seed) {
    loadRun(seed);
    state_ = GameState::Running;
}

void Game::loadRun(std::uint32_t seed) {
    inspector_.leave();
    generator_.reset(seed);
    track_.reset(generator_);
    obstacles_.reset(seed);
    obstacles_.fill(track_.chunks(), difficultyTuning_.baseSpeed,
                    difficultyTuning_.progressAt(0.0F), difficultyTuning_.densityAt(0.0F));
    collectibles_.reset(seed);
    collectibles_.fill(track_.chunks(), obstacles_);
    std::cout << "game: seed " << seed << "\n";
    player_.reset();
    characterRig_.reset();
    companionRig_.reset(player_.x());
    runTime_ = 0.0F;
    timeOfDay_ = skyTuning_.startTime;
    speed_ = difficultyTuning_.baseSpeed;
    camera_ = chaseCamera();
    rebasedMeters_ = 0.0F;
    newBest_ = false;
    settleBlend(); // the player jumped back to the start line: nothing to blend from
}

void Game::endRun() {
    if (state_ != GameState::Running && state_ != GameState::Paused) {
        return;
    }
    const int meters = wholeMeters();
    newBest_ = meters > bestDistance_;
    bestDistance_ = std::max(bestDistance_, meters);
    std::cout << "game: over after " << meters << " m, seed " << generator_.seed()
              << " (Space to retry)\n";
    state_ = GameState::GameOver;
}

void Game::restart() {
    startRun(generator_.seed() + 1);
}

void Game::setBestDistance(int meters) noexcept {
    bestDistance_ = std::clamp(meters, 0, screens::kMaxNumber);
}

int Game::bestDistance() const noexcept {
    return bestDistance_;
}

bool Game::newBest() const noexcept {
    return newBest_;
}

bool Game::quitRequested() const noexcept {
    return quitRequested_;
}

float Game::timeOfDay() const noexcept {
    return timeOfDay_;
}

const engine::PostSettings& Game::postOf(GameState state) noexcept {
    switch (state) {
    case GameState::Running:
        return kPost;
    case GameState::Menu:
    case GameState::Paused:
        return kScreenPost;
    case GameState::GameOver:
        return kGameOverPost;
    default:
        return kPost;
    }
}

void Game::advanceRun(float deltaTime, const PlayInput& input) {
    runTime_ += deltaTime;
    if (skyTuning_.dayLength > 0.0F) {
        timeOfDay_ += deltaTime / skyTuning_.dayLength;
        timeOfDay_ -= std::floor(timeOfDay_);
    }
    const float xBefore = player_.x();
    player_.update(deltaTime, input);

    speed_ = difficultyTuning_.speedAt(distance());
    const float advance = speed_ * deltaTime;
    const int steps = std::max(1, static_cast<int>(std::ceil(advance / kMaxStep)));
    for (int i = 0; i < steps && state_ == GameState::Running; ++i) {
        player_.moveForward(advance / static_cast<float>(steps));
        track_.update(player_.z(), generator_);
        obstacles_.fill(track_.chunks(), speed_, difficultyTuning_.progressAt(distance()),
                        difficultyTuning_.densityAt(distance()));
        collectibles_.fill(track_.chunks(), obstacles_);
        player_.setGround(track_.floorAt(player_.z()));
        const Aabb playerBox = player_.box();
        collectibles_.collect(playerBox);
        const Obstacle* obstacle = obstacles_.hit(playerBox);
        if (!ghost_ && obstacle != nullptr) {
            endRun();
        }
    }
    // What the rig reads: the ground covered, how fast the lane change moves the runner
    // sideways, and where in the jump's arc it is.
    const float takeoffSpeed = player_.tuning().takeoffSpeed();
    characterRig_.update(
        deltaTime, {.distance = advance,
                    .lateralSpeed = deltaTime > 0.0F ? (player_.x() - xBefore) / deltaTime : 0.0F,
                    .rise = takeoffSpeed > 0.0F ? player_.verticalSpeed() / takeoffSpeed : 0.0F,
                    .state = player_.state()});
    companionRig_.update(deltaTime, {.distance = advance, .playerX = player_.x()});
    obstacles_.tick(player_.z());
    collectibles_.tick(deltaTime, player_.z());

    rebaseIfFar();

    camera_ = chaseCamera();
}

void Game::applyAtmosphere(engine::Renderer& renderer, const SkyState& sky) const {
    renderer.setSky(sky.colors);
    if (inspector_.active()) { // the orbit walk looks at the scene as it is
        renderer.setFog(engine::Renderer::kNoFog, engine::Renderer::kNoFog);
        renderer.setPost({});
        return;
    }
    renderer.setFog(kFogStart, kFogEnd);
    renderer.setPost(postOf(state_));
}

void Game::submitChunks(engine::Renderer& renderer, float outside, FrameLights& lights) const {
    std::array<engine::BrightnessZone, Track::kChunkCount> zones{};
    std::size_t zoneCount{0};

    LightTuning lightTuning = lightTuning_;
    lightTuning.outside *= outside;

    for (const PlacedChunk& chunk : track_.chunks()) {
        if (chunk.prefab == nullptr) {
            continue;
        }

        for (const Placement& p : chunk.prefab->placements) {
            if (p.kitAsset == nullptr) {
                continue;
            }
            const engine::Mesh& mesh = meshes_.mesh(p.kitAsset->index);
            const math::Vec3 pos(p.position.x, chunk.baseY + p.position.y,
                                 chunk.zEnd() + p.position.z);
            const math::Mat4 modelMatrix = math::translate(pos) *
                                           math::rotateY(math::radians(p.rotY)) *
                                           math::scale(math::Vec3(p.scale, p.scale, p.scale));
            renderer.submitMesh(mesh, modelMatrix);

            gatherLight(*p.kitAsset, modelMatrix, lights.lights, lights.count);
        }

        zones[zoneCount++] = {
            .zStart = chunk.zStart,
            .zEnd = chunk.zEnd(),
            .value = daylightLevel(chunk.prefab->daylightFactor, lightTuning),
        };
    }

    renderer.setBrightnessZones({zones.data(), zoneCount});
}

void Game::applyLights(engine::Renderer& renderer, FrameLights& lights) const {
    const float playerZ = player_.z();
    const std::size_t kept = std::min(lights.count, engine::Renderer::kMaxPointLights);
    if (kept < lights.count) {
        std::nth_element(
            lights.lights.begin(), lights.lights.begin() + static_cast<std::ptrdiff_t>(kept),
            lights.lights.begin() + static_cast<std::ptrdiff_t>(lights.count),
            [playerZ](const engine::PointLight& a, const engine::PointLight& b) {
                return std::fabs(a.position.z - playerZ) < std::fabs(b.position.z - playerZ);
            });
    }
    renderer.setPointLights({lights.lights.data(), kept});
}

void Game::submitActors(engine::Renderer& renderer, float alpha) const {
    const math::Vec3 feet = math::lerp(previousFeet_, player_.position(), alpha);
    submitParts(renderer, meshes_, characterRig_.meshes(), characterRig_.pose(feet));

    // The kitten keeps its place beside the blended feet, on the floor under itself.
    const float companionZ = feet.z + CompanionRig::kOffsetZ;
    submitParts(renderer, meshes_, companionRig_.meshes(),
                companionRig_.pose(track_.floorAt(companionZ), companionZ));
}

void Game::drawInterface(engine::Renderer& renderer) const {
    // The run hud first: quads draw in submit order. A screen shows the same numbers on its
    // panel, so the hud is the run's alone, and the orbit walk through a stopped run keeps it.
    if (state_ == GameState::Running || (inspector_.active() && state_ != GameState::Menu)) {
        screens::drawRunHud(renderer, font_, wholeMeters(), collectibles_.score());
    }
    if (inspector_.active()) { // the orbit walk looks at the scene, not at a screen
        return;
    }
    switch (state_) {
    case GameState::Menu:
        screens::drawMenu(renderer, font_, bestDistance_);
        break;
    case GameState::Paused:
        screens::drawPause(renderer, font_, wholeMeters(), collectibles_.score());
        break;
    case GameState::GameOver:
        screens::drawGameOver(renderer, font_, wholeMeters(), collectibles_.score(), bestDistance_,
                              newBest_);
        break;
    case GameState::Running:
        break;
    }
}

int Game::wholeMeters() const noexcept {
    // Clamp as a float first: a value past INT_MAX must not reach the int conversion.
    return static_cast<int>(std::clamp(distance(), 0.0F, static_cast<float>(screens::kMaxNumber)));
}

engine::Camera Game::chaseCamera() const noexcept {
    const math::Vec3 playerPos = player_.position();
    const float floorY = track_.floorAt(playerPos.z);
    return engine::Camera{
        .position = math::Vec3(0.0F, floorY + kCameraHeight, playerPos.z + kCameraBack),
        .target = math::Vec3(0.0F, floorY + kLookAtHeight, playerPos.z - kLookAhead),
        .up = math::Vec3(0.0F, 1.0F, 0.0F),
        .zFar = kFarPlane,
    };
}

void Game::settleBlend() noexcept {
    previousFeet_ = player_.position();
    previousCamera_ = camera_;
}

void Game::rebaseIfFar() noexcept {
    if (-player_.z() >= kRebaseDistance) {
        const float dz = kRebaseDistance;
        track_.rebaseOrigin(dz);
        obstacles_.rebaseOrigin(dz);
        collectibles_.rebaseOrigin(dz);
        player_.rebaseOrigin(dz);
        previousCamera_.position.z += dz;
        previousCamera_.target.z += dz;
        previousFeet_.z += dz;
        rebasedMeters_ += dz;
    }
}

Game::Game(MeshRegistry meshes, ChunkLibrary chunkLibrary, Kit kit, CharacterRig characterRig,
           CompanionRig companionRig, CollectibleField collectibles, ObstacleField obstacles,
           engine::Font font, std::uint32_t seed, GameTuning tuning)
    : meshes_{std::move(meshes)}, chunkLibrary_{std::move(chunkLibrary)}, kit_{std::move(kit)},
      font_{font}, characterRig_{characterRig}, companionRig_{companionRig},
      collectibles_{collectibles}, obstacles_{obstacles},
      chunkPool_{chunkLibrary_.withTag(kKitTag)}, generator_{chunkPool_, seed, tuning.generator},
      player_{tuning.player}, difficultyTuning_{tuning.difficulty}, skyTuning_{tuning.sky},
      lightTuning_{tuning.light} {
    loadRun(seed); // state_ starts as Menu: the first run waits behind it
}

} // namespace game
