#include "game/game.hpp"

#include "game/play/obstacles.hpp"
#include "game/world/tags.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <string_view>
#include <utility>

namespace game {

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

    const int unresolvedAssets = chunkLibrary.resolveAssets(kit);
    if (unresolvedAssets > 0) {
        return std::nullopt;
    }

    const std::optional<RunnerRig> runnerRig = RunnerRig::create(kit);
    if (!runnerRig) {
        return std::nullopt; // RunnerRig::create printed the reason
    }

    const std::optional<KittenRig> kittenRig = KittenRig::create(kit);
    if (!kittenRig) {
        return std::nullopt; // KittenRig::create printed the reason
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

    std::optional<Story> story = Story::load(assetRoot / "story.txt");
    if (!story) {
        return std::nullopt; // Story::load printed the reason
    }

    return Game{std::move(chunkLibrary),
                std::move(kit),
                *runnerRig,
                *kittenRig,
                *collectibles,
                *obstacles,
                Narrator(std::move(*story)),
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
    postTuning_ = tuning.post;
}

void Game::update(float deltaTime, const Input& input) {
    settleBlend();                // before anything moves: what render() blends from
    advanceTransition(deltaTime); // also under the orbit walk: the screen is there on the way back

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

    // A screen's keys wait until the screen has arrived: a press meant for the state before,
    // a jump a moment too late above all, is dropped and starts nothing.
    const MenuInput keys = screenReady() ? input.menu : MenuInput{};

    // One state per step: the press that starts or resumes a run is not also its first jump.
    switch (state_) {
    case GameState::Menu: {
        // Both face the menu's camera: she waits, the kitten sits at her feet.
        runnerRig_.update(deltaTime, {.idle = true, .facing = 1.0F});
        kittenRig_.update(deltaTime, {.playerX = player_.x(), .sit = true, .facing = 1.0F});
        if (keys.confirm) {
            enter(GameState::Running);
            narrator_.raise(StoryEvent::Start); // and the menu's line goes
        } else if (keys.back) {
            quitRequested_ = true;
        }
    } break;
    case GameState::Running: {
        if (input.play.pause) {
            enter(GameState::Paused);
            narrator_.raise(StoryEvent::Pause);
        } else {
            advanceRun(deltaTime, input.play);
        }
    } break;
    case GameState::Paused: {
        // Space, or Escape again: the key that paused the run also takes it back.
        if (keys.confirm || keys.resume) {
            enter(GameState::Running);
            narrator_.dismiss(); // the run's own line, if one was up, shows again
        } else if (keys.back) {
            quitRequested_ = true; // Q closes the game from every screen
        }
    } break;
    case GameState::GameOver: {
        // The run is over and the scene lives on. A crash in the air comes down, the runner
        // falls back onto its seat and breathes, and the kitten stops beside it and sits.
        player_.fall(deltaTime);
        runnerRig_.update(deltaTime, {.state = player_.state(), .crashed = true});
        kittenRig_.update(deltaTime, {.playerX = player_.x(), .sit = true});
        if (keys.confirm) {
            restart();
        } else if (keys.back) {
            quitRequested_ = true;
        }
    } break;
    }
}

void Game::enter(GameState next) noexcept {
    // Back to where it came from before it had arrived: go on from the same place, the other
    // way, so nothing on screen jumps.
    transition_ = next == previousState_ ? 1.0F - transition_ : 0.0F;
    previousState_ = state_;
    state_ = next;
}

void Game::advanceTransition(float deltaTime) noexcept {
    // The fall first: the game-over screen waits until the runner sits.
    if (state_ == GameState::GameOver && runnerRig_.fallTime() < RunnerRig::kSeatTime) {
        return;
    }
    transition_ = std::min(1.0F, transition_ + (deltaTime / kScreenTime));
}

const Track& Game::track() const noexcept {
    return track_;
}

const Player& Game::player() const noexcept {
    return player_;
}

const RunnerRig& Game::runnerRig() const noexcept {
    return runnerRig_;
}

const KittenRig& Game::kittenRig() const noexcept {
    return kittenRig_;
}

const Kit& Game::kit() const noexcept {
    return kit_;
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

math::Vec3 Game::feet(float alpha) const noexcept {
    return math::lerp(previousFeet_, player_.position(), alpha);
}

GameState Game::state() const noexcept {
    return state_;
}

GameState Game::previousState() const noexcept {
    return previousState_;
}

float Game::transition() const noexcept {
    return transition_;
}

bool Game::screenReady() const noexcept {
    return transition_ >= 1.0F;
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

bool Game::stumbling() const noexcept {
    return stumble_.active();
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
    enter(GameState::Running);
    narrator_.raise(StoryEvent::Start);
}

void Game::loadRun(std::uint32_t seed) {
    inspector_.leave();
    generator_.reset(seed);
    track_.reset(generator_);
    stumble_.reset();
    curveSpeed_ = difficultyTuning_.baseSpeed; // before the spawners: both lay for the run
    speed_ = curveSpeed_;
    obstacles_.reset(seed);
    obstacles_.fill(track_.chunks(), runShape(), difficultyTuning_.progressAt(0.0F),
                    difficultyTuning_.densityAt(0.0F));
    collectibles_.reset(seed);
    collectibles_.fill(track_.chunks(), obstacles_, runShape());
    std::cout << "game: seed " << seed << "\n";
    player_.reset();
    runnerRig_.reset();
    kittenRig_.reset(player_.x());
    runTime_ = 0.0F;
    timeOfDay_ = skyTuning_.startTime;
    camera_ = stepCamera();
    rebasedMeters_ = 0.0F;
    newBest_ = false;
    narrator_.reset(seed);
    milestones_ = 0;
    speedSteps_ = 0;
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
    enter(GameState::GameOver);
    narrator_.raise(newBest_ ? StoryEvent::Best : StoryEvent::Crash);
}

void Game::restart() {
    startRun(generator_.seed() + 1);
}

void Game::setBestDistance(int meters) noexcept {
    bestDistance_ = std::clamp(meters, 0, kMaxMeters);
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

const StoryLine* Game::speech() const noexcept {
    return narrator_.current();
}

RunShape Game::runShape() const noexcept {
    const PlayerTuning& tuning = player_.tuning();
    return {
        .speed = curveSpeed_, // not the run's: a stumble must not shorten the arcs
        .jumpHeight = tuning.jumpHeight,
        .jumpDuration = tuning.jumpDuration,
        .laneEase = tuning.laneEase,
    };
}

const LightTuning& Game::lightTuning() const noexcept {
    return lightTuning_;
}

const engine::PostSettings& Game::postTuning() const noexcept {
    return postTuning_;
}

void Game::advanceRun(float deltaTime, const PlayInput& input) {
    runTime_ += deltaTime;
    if (skyTuning_.dayLength > 0.0F) {
        timeOfDay_ += deltaTime / skyTuning_.dayLength;
        timeOfDay_ -= std::floor(timeOfDay_);
    }
    const float xBefore = player_.x();
    player_.update(deltaTime, input);

    // The curve's speed is what the obstacles and the coins are laid for; a stumble slows
    // only the run itself.
    stumble_.update(deltaTime);
    curveSpeed_ = difficultyTuning_.speedAt(distance());
    speed_ = curveSpeed_ * stumble_.speedFactor();
    const float advance = speed_ * deltaTime;
    const int steps = std::max(1, static_cast<int>(std::ceil(advance / kMaxStep)));
    bool apex{false}; // this step took the top coin of an arc
    for (int i = 0; i < steps && state_ == GameState::Running; ++i) {
        player_.moveForward(advance / static_cast<float>(steps));
        track_.update(player_.z(), generator_);
        const RunShape run = runShape();
        obstacles_.fill(track_.chunks(), run, difficultyTuning_.progressAt(distance()),
                        difficultyTuning_.densityAt(distance()));
        collectibles_.fill(track_.chunks(), obstacles_, run);
        player_.setGround(track_.floorAt(player_.z()));
        const Aabb playerBox = player_.box();
        apex = collectibles_.collect(playerBox).apex || apex;
        const Obstacle* obstacle = ghost_ ? nullptr : obstacles_.hit(playerBox);
        if (obstacle != nullptr) {
            meet(*obstacle, playerBox);
        }
    }
    // What the rig reads: the ground covered, how fast the lane change moves the runner
    // sideways, and where in the jump's arc it is.
    const float takeoffSpeed = player_.tuning().takeoffSpeed();
    // Out of the menu the two turn back round to the track as the camera leaves its shot.
    const float facing = menuShot();
    runnerRig_.update(
        deltaTime, {.distance = advance,
                    .lateralSpeed = deltaTime > 0.0F ? (player_.x() - xBefore) / deltaTime : 0.0F,
                    .rise = takeoffSpeed > 0.0F ? player_.verticalSpeed() / takeoffSpeed : 0.0F,
                    .state = player_.state(),
                    .facing = facing});
    kittenRig_.update(deltaTime, {.distance = advance, .playerX = player_.x(), .facing = facing});
    obstacles_.tick(player_.z());
    obstacles_.settle(deltaTime);
    collectibles_.tick(deltaTime, player_.z());

    rebaseIfFar();

    camera_ = stepCamera();

    if (state_ == GameState::Running) { // a crash in this step has had its own line
        narrate(deltaTime, apex);
    }
}

void Game::meet(const Obstacle& obstacle, const Aabb& playerBox) {
    const CellKind kind = obstacles_.specOf(obstacle).cellKind;
    if (stumble_.classify(playerBox, player_.state(), obstacle.box, kind) == HitKind::Crash) {
        endRun();
        return;
    }
    // From above: the player bounces off the top, the obstacle goes over and is done with,
    // and the run goes on, slower for a while.
    obstacles_.spend(obstacle);
    player_.bounce(Stumble::kBounce * player_.tuning().takeoffSpeed());
    stumble_.start();
    narrator_.raise(StoryEvent::Near);
}

void Game::narrate(float deltaTime, bool apex) noexcept {
    narrator_.update(deltaTime);

    // The first that speaks keeps the bubble, so the rarest goes first. Each is counted from
    // distance(), which an origin rebase does not move, and a long step that passes two marks
    // speaks once.
    if (const int marks = static_cast<int>(distance() / kMilestone); marks > milestones_) {
        milestones_ = marks;
        narrator_.raise(StoryEvent::Milestone);
    }
    const int parts = static_cast<int>(difficultyTuning_.progressAt(distance()) *
                                       static_cast<float>(kSpeedSteps));
    if (parts > speedSteps_) {
        speedSteps_ = parts;
        narrator_.raise(StoryEvent::Faster);
    }

    // The top coin of an arc: only a jump over the obstacle under it reaches that high.
    if (apex) {
        narrator_.raise(StoryEvent::Coins);
    }
}

int Game::wholeMeters() const noexcept {
    // Clamp as a float first: a value past INT_MAX must not reach the int conversion. The cap
    // itself rounds up as a float, so the int is clamped once more.
    const float clamped = std::clamp(distance(), 0.0F, static_cast<float>(kMaxMeters));
    return std::min(static_cast<int>(clamped), kMaxMeters);
}

engine::Camera Game::menuCamera() const noexcept {
    const math::Vec3 playerPos = player_.position();
    const float floorY = track_.floorAt(playerPos.z);
    const float x = playerPos.x - kMenuCameraSide;
    return engine::Camera{
        .position = math::Vec3(x, floorY + kMenuCameraHeight, playerPos.z + kMenuCameraBack),
        .target = math::Vec3(x, floorY + kMenuLookAtHeight, playerPos.z - kLookAhead),
        .up = math::Vec3(0.0F, 1.0F, 0.0F),
        .zFar = kFarPlane,
    };
}

float Game::menuShot() const noexcept {
    if (state_ == GameState::Menu) {
        return 1.0F;
    }
    const bool leaving = state_ == GameState::Running && previousState_ == GameState::Menu;
    return leaving ? 1.0F - transition_ : 0.0F;
}

engine::Camera Game::stepCamera() const noexcept {
    const float shot = math::smoothstep(menuShot());
    engine::Camera camera = chaseCamera();
    if (shot > 0.0F) {
        const engine::Camera menu = menuCamera();
        camera.position = math::lerp(camera.position, menu.position, shot);
        camera.target = math::lerp(camera.target, menu.target, shot);
    }
    return camera;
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

Game::Game(ChunkLibrary chunkLibrary, Kit kit, RunnerRig runnerRig, KittenRig kittenRig,
           CollectibleField collectibles, ObstacleField obstacles, Narrator narrator,
           std::uint32_t seed, GameTuning tuning)
    : chunkLibrary_{std::move(chunkLibrary)}, kit_{std::move(kit)}, runnerRig_{runnerRig},
      kittenRig_{kittenRig}, collectibles_{collectibles}, obstacles_{obstacles},
      chunkPool_{chunkLibrary_.withTag(kKitTag)}, generator_{chunkPool_, seed, tuning.generator},
      player_{tuning.player}, difficultyTuning_{tuning.difficulty}, skyTuning_{tuning.sky},
      lightTuning_{tuning.light}, postTuning_{tuning.post}, narrator_{std::move(narrator)} {
    loadRun(seed); // state_ starts as Menu: the first run waits behind it
    narrator_.raise(StoryEvent::Menu);
    // The menu opens settled: she is turned to its camera and waiting, the kitten sits.
    constexpr float kSettle{1.0F}; // seconds, more than either pose takes to come
    runnerRig_.update(kSettle, {.idle = true, .facing = 1.0F});
    kittenRig_.update(kSettle, {.playerX = player_.x(), .sit = true, .facing = 1.0F});
}

} // namespace game
