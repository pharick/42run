#pragma once

#include "engine/render/camera.hpp"
#include "game/inspector.hpp"
#include "game/play/collectibles.hpp"
#include "game/play/difficulty.hpp"
#include "game/play/input.hpp"
#include "game/play/obstacles.hpp"
#include "game/play/player.hpp"
#include "game/play/stumble.hpp"
#include "game/rig/kitten.hpp"
#include "game/rig/runner.hpp"
#include "game/story/narrator.hpp"
#include "game/story/story.hpp"
#include "game/tuning.hpp"
#include "game/world/daylight.hpp"
#include "game/world/generator.hpp"
#include "game/world/kit.hpp"
#include "game/world/sky.hpp"
#include "game/world/track.hpp"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

namespace game {

/**
 * Where the run is: Menu with a fresh run loaded behind it, Running until a collision or a pause,
 * Paused with everything frozen, GameOver until a retry.
 */
enum class GameState : std::uint8_t {
    Menu,
    Running,
    Paused,
    GameOver,
};

/**
 * The whole runner as state and rules: owns the kit, chunk library, generator, track, player,
 * the two rigs and the camera. Per fixed step: update(dt, input). It draws nothing: a GameView
 * reads it once per frame, with `alpha` the part of the next step already elapsed. Starts on
 * the menu; a run ends on a collision and the next one takes the next seed. Keeps the best
 * distance, which main loads and saves. Prints the seed line and the game-over line on
 * std::cout.
 */
class Game {
public:
    static constexpr float kFarPlane{80.0F}; // m
    static constexpr std::uint32_t kDefaultSeed{42};
    static constexpr float kMaxStep{0.3F};           // m per collision sub-step
    static constexpr float kCameraHeight{2.5F};      // eye y
    static constexpr float kCameraBack{4.5F};        // eye z offset behind the player
    static constexpr float kLookAtHeight{1.1F};      // target y
    static constexpr float kLookAhead{8.0F};         // target z offset ahead of the player
    static constexpr float kMenuCameraHeight{1.35F}; // the menu's shot: eye y, about her own
    static constexpr float kMenuCameraBack{3.2F};    // eye z offset behind the player
    static constexpr float kMenuCameraSide{1.3F}; // eye to her left: she stands right of the panel
    static constexpr float kMenuLookAtHeight{1.1F};                       // target y
    static constexpr float kRebaseDistance{40.0F * ChunkPrefab::kLength}; // m; whole chunks
    static constexpr int kMaxMeters{999'999'999}; // whole m, the most a run or the best counts
    static constexpr float kMilestone{250.0F};    // m between two milestones Mint speaks at
    static constexpr int kSpeedSteps{3};          // parts of the speed ramp she remarks on
    static constexpr float kScreenTime{0.25F};    // seconds a screen takes to come or go

    /**
     * Loads the kit, the chunks, tuning.txt and story.txt from under `assetRoot`, loads the first
     * run with `seed` and shows the menu over it. Prints the reason and returns nullopt on
     * failure.
     */
    [[nodiscard]] static std::optional<Game> create(const std::filesystem::path& assetRoot,
                                                    std::uint32_t seed = kDefaultSeed);
    /** As above with an already loaded `tuning` instead of the asset root's tuning.txt. */
    [[nodiscard]] static std::optional<Game> create(const std::filesystem::path& assetRoot,
                                                    std::uint32_t seed, const GameTuning& tuning);

    Game(const Game&) = delete;
    Game(Game&&) noexcept = default;

    Game& operator=(const Game&) = delete;
    Game& operator=(Game&&) noexcept = default;

    ~Game() = default;

    /**
     * Takes new tuning: player feel, the curve, the spawn rhythm, the light settings and the
     * run's look from the next frame, the generator rules and the opening from the next restart.
     * Never prints.
     */
    void applyTuning(const GameTuning& tuning);

    /**
     * One step of `deltaTime` seconds in the current state, at most one change of state per
     * call. Menu: `confirm` starts the loaded run. Running: `pause` pauses, else the run
     * advances: player input, speed from the difficulty curve, the move split into sub-steps of
     * at most kMaxStep with a collision test after each, then the camera. Paused: `confirm` or
     * `resume` resumes. GameOver: the runner falls and the kitten sits; `confirm` retries with
     * the next seed. On each of the three screens `back` asks to quit. A change of state takes
     * kScreenTime to arrive, and until screenReady() `confirm`, `back` and `resume` are
     * dropped; the run's own keys always work. The inspect toggle works in any state, and
     * `resume` leaves the orbit walk. Keeps the feet and the camera it started from, so
     * feet() and camera() can blend from them. Never allocates.
     */
    void update(float deltaTime, const Input& input);

    /**
     * The game's camera with eye and target blended by `alpha`: 0 where the last step started,
     * 1 where it ended. It is the chase camera in a run and on the screens of a run, the
     * menu's shot on the menu, and on the way from the menu into the first run the two mixed
     * by transition(), eased. The orbit camera, unblended, while inspecting.
     */
    [[nodiscard]] engine::Camera camera(float alpha = 1.0F) const noexcept;
    /**
     * The menu's shot: close, at eye level, kMenuCameraSide to the left of the runner and
     * looking down the track, so she stands in the right part of the picture facing it.
     */
    [[nodiscard]] engine::Camera menuCamera() const noexcept;
    /** The player's feet blended by `alpha` as in camera(): where the actors are drawn. */
    [[nodiscard]] math::Vec3 feet(float alpha = 1.0F) const noexcept;
    [[nodiscard]] const Track& track() const noexcept;
    [[nodiscard]] const Player& player() const noexcept;
    [[nodiscard]] const RunnerRig& runnerRig() const noexcept;
    [[nodiscard]] const KittenRig& kittenRig() const noexcept;
    /** The kit every AssetId of this game indexes; valid until the game moves or dies. */
    [[nodiscard]] const Kit& kit() const noexcept;
    [[nodiscard]] GameState state() const noexcept;
    /** The state the game was in before state(); the same state on a fresh game. */
    [[nodiscard]] GameState previousState() const noexcept;
    /**
     * How far the change from previousState() to state() has come: 0 when it begins, 1 once
     * arrived, evenly over kScreenTime seconds of update(). A change back to where the game
     * came from begins where the unfinished one stood. On game over it waits until the
     * runner's seat has landed, RunnerRig::kSeatTime on the fall's clock, so the fall is seen
     * before the screen comes. A fresh game has arrived.
     */
    [[nodiscard]] float transition() const noexcept;
    /** True once transition() is 1: `confirm`, `back` and `resume` work. */
    [[nodiscard]] bool screenReady() const noexcept;
    /** Seconds of the current run. */
    [[nodiscard]] float runTime() const noexcept;
    /** Metres run this run, across rebases. */
    [[nodiscard]] float distance() const noexcept;
    /** distance() in whole metres, clamped to [0, kMaxMeters]. */
    [[nodiscard]] int wholeMeters() const noexcept;
    /** What the run moves at now, m/s: the difficulty curve's speed, less while stumbling. */
    [[nodiscard]] float speed() const noexcept;
    /** True while a stumble's slow-down is wearing off. */
    [[nodiscard]] bool stumbling() const noexcept;
    [[nodiscard]] std::uint32_t seed() const noexcept;
    [[nodiscard]] int score() const noexcept;
    /** The coins of the run and their pops; the view draws from it. */
    [[nodiscard]] const CollectibleField& collectibles() const noexcept;
    [[nodiscard]] const ObstacleField& obstacles() const noexcept;
    [[nodiscard]] const Inspector& inspector() const noexcept;

    /** Collisions off: obstacles are drawn and F1 outlines them, but never end the run. */
    void setGhost(bool ghost) noexcept;
    [[nodiscard]] bool ghost() const noexcept;

    /** Loads a run with `seed` (the seed line is printed) and switches to Running. */
    void startRun(std::uint32_t seed);
    /**
     * Switches a run in progress (Running or Paused) to GameOver, raises the best distance when
     * the run beat it and prints the game-over line; a no-op in any other state.
     */
    void endRun();
    /** startRun with the current seed + 1. */
    void restart();

    /** Best distance of any finished run, whole m; main loads it and saves it when it grows. */
    void setBestDistance(int meters) noexcept;
    [[nodiscard]] int bestDistance() const noexcept;
    /** True when the run that just ended set bestDistance(); cleared by the next start. */
    [[nodiscard]] bool newBest() const noexcept;
    /** True once `back` was pressed on a screen; main leaves the loop. */
    [[nodiscard]] bool quitRequested() const noexcept;
    /** Time of day of the current run, 0 midnight to 1. */
    [[nodiscard]] float timeOfDay() const noexcept;
    /**
     * What Mint says now, or null: a line of the menu, the pause or the end of a run for as
     * long as that screen is up, or of something in the run for Narrator::kHold seconds. It
     * follows the run's seed. Valid until the next update() or until the game moves.
     */
    [[nodiscard]] const StoryLine* speech() const noexcept;
    /** The light levels of the tuning file, before the sky scales the outside one. */
    [[nodiscard]] const LightTuning& lightTuning() const noexcept;
    /** The run's look, from the tuning; the view builds each state's look from it. */
    [[nodiscard]] const engine::PostSettings& postTuning() const noexcept;

private:
    explicit Game(ChunkLibrary chunkLibrary, Kit kit, RunnerRig runnerRig, KittenRig kittenRig,
                  CollectibleField collectibles, ObstacleField obstacles, Narrator narrator,
                  std::uint32_t seed, GameTuning tuning);

    /** The chase camera for where the player stands now: behind and above the floor there. */
    [[nodiscard]] engine::Camera chaseCamera() const noexcept;
    /**
     * How much of the menu's shot is on: 1 on the menu, falling evenly to 0 with the
     * transition into the first run, 0 everywhere else. The camera and the two rigs ease it.
     */
    [[nodiscard]] float menuShot() const noexcept;
    /** This step's camera: the chase camera, with the menu's shot mixed in by menuShot(). */
    [[nodiscard]] engine::Camera stepCamera() const noexcept;
    /** Makes the blend start equal the current state, so a teleport is not swept across. */
    void settleBlend() noexcept;
    /** Shifts the world by kRebaseDistance toward +z once the player is that far down -z. */
    void rebaseIfFar() noexcept;
    /**
     * Reseeds the generator, refills the track, resets the player, the rigs, the run's counters
     * and the blend, leaves the orbit walk and prints the seed line. The state is the caller's.
     */
    void loadRun(std::uint32_t seed);
    /** Changes the state to `next` and begins the transition to it. */
    void enter(GameState next) noexcept;
    /** Moves the transition on by `deltaTime` seconds; see transition(). */
    void advanceTransition(float deltaTime) noexcept;
    /** The Running step of update(): input, the move, collisions, the rigs, rebase, camera. */
    void advanceRun(float deltaTime, const PlayInput& input);
    /**
     * Moves the player `advance` m down the track in sub-steps of at most kMaxStep, each one
     * recycling the track, filling the new slots, taking coins and meeting obstacles; stops
     * when the run ends. True when a sub-step took the top coin of an arc.
     */
    [[nodiscard]] bool travel(float advance);
    /** Lays obstacles and coins into every slot not filled yet, for the distance run so far. */
    void fillAhead() noexcept;
    /**
     * The menu's pose, `deltaTime` seconds on: both face its camera, she waits and the kitten
     * sits at her feet.
     */
    void poseForMenu(float deltaTime) noexcept;
    /**
     * The first contact of the player's box `playerBox` with `obstacle`: a crash ends the run,
     * a hit from above starts a stumble, spends the obstacle and tells the narrator.
     */
    void meet(const Obstacle& obstacle, const Aabb& playerBox);
    /**
     * Gives the narrator `deltaTime` seconds and tells it what this step brought: a milestone,
     * a part of the speed ramp passed, the top coin of an arc (`apex`).
     */
    void narrate(float deltaTime, bool apex) noexcept;
    /**
     * The player's path at the curve's speed of now, stumble or not: what the obstacles of a
     * new slot are spaced for and its coins laid along.
     */
    [[nodiscard]] RunShape runShape() const noexcept;

    ChunkLibrary chunkLibrary_;
    Kit kit_;

    RunnerRig runnerRig_;
    KittenRig kittenRig_;

    CollectibleField collectibles_;
    ObstacleField obstacles_;

    std::vector<const ChunkPrefab*> chunkPool_;
    Generator generator_;
    Track track_;
    Player player_;
    engine::Camera camera_;
    GameState state_{GameState::Menu};
    GameState previousState_{GameState::Menu}; // where state_ was entered from
    float transition_{1.0F};                   // 0 the change began, 1 it has arrived
    DifficultyTuning difficultyTuning_;
    SkyTuning skyTuning_;
    LightTuning lightTuning_;
    engine::PostSettings postTuning_; // the run's look
    Inspector inspector_;
    Narrator narrator_;
    int milestones_{0};             // marks of kMilestone passed this run
    int speedSteps_{0};             // parts of the speed ramp passed this run, 0 to kSpeedSteps
    math::Vec3 previousFeet_{};     // player position when the last step started, m
    engine::Camera previousCamera_; // camera_ when the last step started
    Stumble stumble_;
    float curveSpeed_{difficultyTuning_.baseSpeed}; // m/s the curve gives here; the spawners'
    float speed_{difficultyTuning_.baseSpeed};      // m/s the run moves at; less in a stumble
    float runTime_{0.0F};
    float timeOfDay_{0.0F};     // 0 midnight to 1, 0.5 noon
    float rebasedMeters_{0.0F}; // m shifted so far this run; distance() adds it
    int bestDistance_{0};       // whole m, the best finished run
    bool newBest_{false};       // the run that just ended raised bestDistance_
    bool quitRequested_{false};
    bool ghost_{false};
};

} // namespace game
