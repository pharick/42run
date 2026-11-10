#pragma once

#include "engine/camera.hpp"
#include "engine/renderer.hpp"
#include "game/character.hpp"
#include "game/collectibles.hpp"
#include "game/companion.hpp"
#include "game/difficulty.hpp"
#include "game/generator.hpp"
#include "game/hud.hpp"
#include "game/input.hpp"
#include "game/inspector.hpp"
#include "game/kit.hpp"
#include "game/obstacles.hpp"
#include "game/player.hpp"
#include "game/track.hpp"
#include "game/tuning.hpp"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

namespace game {

/** Running until a collision; GameOver until a restart. */
enum class GameState : std::uint8_t {
    Running,
    GameOver,
};

/**
 * The whole runner: owns the meshes, kit, chunk library, generator, track, player, HUD and camera.
 * Per fixed step: update(dt, input); per frame: render(renderer, alpha), with `alpha` the part of
 * the next step already elapsed. A run ends on a collision and restarts with the next seed on
 * `restart`. Prints the seed line and the game-over line on std::cout.
 */
class Game {
public:
    static constexpr float kFarPlane{80.0F}; // m
    static constexpr uint32_t kDefaultSeed{42};
    static constexpr float kMaxStep{0.3F}; // m per collision sub-step
    static constexpr math::Vec3 kRunningClearColor{math::Vec3(0.16F, 0.17F, 0.20F)};
    static constexpr math::Vec3 kGameOverClearColor{math::Vec3(0.30F, 0.12F, 0.12F)};
    static constexpr float kCameraHeight{2.5F}; // eye y
    static constexpr float kCameraBack{4.5F};   // eye z offset behind the player
    static constexpr float kLookAtHeight{1.1F}; // target y
    static constexpr float kLookAhead{8.0F};    // target z offset ahead of the player
    static constexpr float kFogStart{35.0F};    // m from the eye
    static constexpr float kFogEnd{75.0F};      // m, under kFarPlane
    static constexpr float kRebaseDistance{40.0F * ChunkPrefab::kLength}; // m; whole chunks

    /**
     * Loads every asset under `assetRoot` (meshes, kit, chunks, HUD, tuning.txt) and starts the
     * first run with `seed`. Prints the reason and returns nullopt on failure. Needs a current GL
     * context.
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
     * Takes new tuning: player feel, the curve and the spawn rhythm from the next frame, the
     * generator rules and the opening from the next restart. Never prints.
     */
    void applyTuning(const GameTuning& tuning);

    /**
     * Advances the run by one step of `deltaTime` seconds: player input, speed from the difficulty
     * curve, the move split into sub-steps of at most kMaxStep with a collision test after each,
     * then the camera. Keeps the feet and the camera it started from, so render() and camera() can
     * blend from them. Handles restart and the inspect toggle in any state. Never allocates.
     */
    void update(float deltaTime, const Input& input);
    /**
     * Submits chunks, player, HUD and the inspector's overlay. The player and the companion stand
     * at the feet blended by `alpha`: 0 where the last step started, 1 where it ended.
     */
    void render(engine::Renderer& renderer, float alpha = 1.0F) const;

    /**
     * The chase camera with eye and target blended by `alpha` as in render(); the orbit camera,
     * unblended, while inspecting.
     */
    [[nodiscard]] engine::Camera camera(float alpha = 1.0F) const noexcept;
    [[nodiscard]] const Track& track() const noexcept;
    [[nodiscard]] const Player& player() const noexcept;
    [[nodiscard]] GameState state() const noexcept;
    /** Seconds of the current run. */
    [[nodiscard]] float runTime() const noexcept;
    /** Metres run this run, across rebases. */
    [[nodiscard]] float distance() const noexcept;
    /** Current run speed, m/s. */
    [[nodiscard]] float speed() const noexcept;
    [[nodiscard]] std::uint32_t seed() const noexcept;
    [[nodiscard]] int score() const noexcept;
    /** The pickups, for tests and debug views. */
    [[nodiscard]] const CollectibleField& collectibles() const noexcept;
    [[nodiscard]] const ObstacleField& obstacles() const noexcept;
    [[nodiscard]] const Inspector& inspector() const noexcept;

    /** Collisions off: obstacles are drawn and F1 outlines them, but never end the run. */
    void setGhost(bool ghost) noexcept;
    [[nodiscard]] bool ghost() const noexcept;

    /** Reseeds the generator, refills the track, resets the player and prints the seed line. */
    void startRun(std::uint32_t seed);
    /** Switches to GameOver and prints the game-over line; a no-op when already over. */
    void endRun();
    /** startRun with the current seed + 1. */
    void restart();

private:
    /** The gather cap: lights past it are dropped. */
    static constexpr std::size_t kMaxSceneLights{Track::kChunkCount * 24};

    explicit Game(MeshRegistry meshes, ChunkLibrary chunkLibrary, Kit kit, Hud hud,
                  CharacterRig characterRig, CompanionRig companionRig,
                  CollectibleField collectibles, ObstacleField obstacles, std::uint32_t seed,
                  GameTuning tuning);

    /** The chase camera for where the player stands now: behind and above the floor there. */
    [[nodiscard]] engine::Camera chaseCamera() const noexcept;
    /** Makes the blend start equal the current state, so a teleport is not swept across. */
    void settleBlend() noexcept;
    /** Shifts the world by kRebaseDistance toward +z once the player is that far down -z. */
    void rebaseIfFar() noexcept;

    MeshRegistry meshes_;
    ChunkLibrary chunkLibrary_;
    Kit kit_;
    Hud hud_;

    CharacterRig characterRig_;
    CompanionRig companionRig_;

    CollectibleField collectibles_;
    ObstacleField obstacles_;

    std::vector<const ChunkPrefab*> chunkPool_;
    Generator generator_;
    Track track_;
    Player player_;
    engine::Camera camera_;
    GameState state_{GameState::Running};
    DifficultyTuning difficultyTuning_;
    Inspector inspector_;
    math::Vec3 previousFeet_{};     // player position when the last step started, m
    engine::Camera previousCamera_; // camera_ when the last step started
    float speed_{difficultyTuning_.baseSpeed};
    float runTime_{0.0F};
    float rebasedMeters_{0.0F}; // m shifted so far this run; distance() adds it
    bool ghost_{false};
};

} // namespace game
