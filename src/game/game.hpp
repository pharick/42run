#pragma once

#include "engine/camera.hpp"
#include "engine/font.hpp"
#include "engine/renderer.hpp"
#include "game/character.hpp"
#include "game/collectibles.hpp"
#include "game/companion.hpp"
#include "game/daylight.hpp"
#include "game/difficulty.hpp"
#include "game/generator.hpp"
#include "game/input.hpp"
#include "game/inspector.hpp"
#include "game/kit.hpp"
#include "game/mesh_registry.hpp"
#include "game/obstacles.hpp"
#include "game/player.hpp"
#include "game/sky.hpp"
#include "game/track.hpp"
#include "game/tuning.hpp"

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
 * The whole runner: owns the meshes, kit, chunk library, generator, track, player, camera and
 * the interface font. Per fixed step: update(dt, input); per frame: render(renderer, alpha),
 * with `alpha` the part of the next step already elapsed. Starts on the menu; a run ends on a
 * collision and the next one takes the next seed. Keeps the best distance, which main loads and
 * saves. Prints the seed line and the game-over line on std::cout.
 */
class Game {
public:
    static constexpr float kFarPlane{80.0F}; // m
    static constexpr uint32_t kDefaultSeed{42};
    static constexpr float kMaxStep{0.3F};      // m per collision sub-step
    static constexpr float kCameraHeight{2.5F}; // eye y
    static constexpr float kCameraBack{4.5F};   // eye z offset behind the player
    static constexpr float kLookAtHeight{1.1F}; // target y
    static constexpr float kLookAhead{8.0F};    // target z offset ahead of the player
    static constexpr float kFogStart{35.0F};    // m from the eye
    static constexpr float kFogEnd{75.0F};      // m, under kFarPlane
    static constexpr float kRebaseDistance{40.0F * ChunkPrefab::kLength}; // m; whole chunks

    /** The run's look: a soft vignette, a little more color and contrast. */
    static constexpr engine::PostSettings kPost{
        .vignette = 0.6F,
        .saturation = 1.35F,
        .contrast = 1.15F,
        .outline = 0.5F,
    };
    /**
     * Behind the menu and the pause: the run's picture a little darker and calmer. The panel
     * carries the text (M4.17c), so the scene only has to step back, not to go gray.
     */
    static constexpr engine::PostSettings kScreenPost{
        .vignette = 0.7F,
        .saturation = 0.9F,
        .contrast = 1.05F,
        .tint = math::Vec3(0.7F, 0.7F, 0.7F),
        .outline = 0.5F,
    };
    /** Behind the game over: darker, half its colour gone, and a little red. */
    static constexpr engine::PostSettings kGameOverPost{
        .vignette = 0.8F,
        .saturation = 0.5F,
        .contrast = 1.05F,
        .tint = math::Vec3(0.66F, 0.5F, 0.5F),
        .outline = 0.5F,
    };

    /**
     * Loads every asset under `assetRoot` (meshes, kit, chunks, font, tuning.txt), loads the first
     * run with `seed` and shows the menu over it. Prints the reason and returns nullopt on
     * failure. Needs a current GL context.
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
     * Takes new tuning: player feel, the curve, the spawn rhythm and the light settings from the
     * next frame, the generator rules and the opening from the next restart. Never prints.
     */
    void applyTuning(const GameTuning& tuning);

    /**
     * One step of `deltaTime` seconds in the current state, at most one transition per call.
     * Menu: `confirm` starts the loaded run. Running: `pause` pauses, else the run advances:
     * player input, speed from the difficulty curve, the move split into sub-steps of at most
     * kMaxStep with a collision test after each, then the camera. Paused: `confirm` or `resume`
     * resumes. GameOver: the runner falls and the companion sits; `confirm` retries with the
     * next seed. On each of the three screens `back` asks to quit. The inspect toggle works in
     * any state, and `resume` leaves the orbit walk. Keeps the feet and the camera it started
     * from, so render() and camera() can blend from them. Never allocates.
     */
    void update(float deltaTime, const Input& input);
    /**
     * Submits chunks, player, the distance and score (not on the menu), the state's screen (not
     * while inspecting) and the inspector's overlay. Behind a screen the post pass darkens the
     * picture so the text reads. The player and the companion stand at the feet blended by `alpha`:
     * 0 where the last step started, 1 where it ended.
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
    /** The post settings behind `state`: kPost for a run, a darker picture behind a screen. */
    [[nodiscard]] static const engine::PostSettings& postOf(GameState state) noexcept;

private:
    /** The gather cap: lights past it are dropped. */
    static constexpr std::size_t kMaxSceneLights{Track::kChunkCount * 24};

    /** The point lights of one frame, gathered before the nearest are kept. */
    struct FrameLights {
        std::array<engine::PointLight, kMaxSceneLights> lights{};
        std::size_t count{0}; // filled so far
    };

    explicit Game(MeshRegistry meshes, ChunkLibrary chunkLibrary, Kit kit,
                  CharacterRig characterRig, CompanionRig companionRig,
                  CollectibleField collectibles, ObstacleField obstacles, engine::Font font,
                  std::uint32_t seed, GameTuning tuning);

    /** Sets the sky, the fog and the post settings; the orbit walk gets no fog and no post. */
    void applyAtmosphere(engine::Renderer& renderer, const SkyState& sky) const;
    /**
     * Submits every chunk placement, sets one brightness zone per slot and gathers the
     * placements' lights. `outside` is the sky's light level, 0 to 1.
     */
    void submitChunks(engine::Renderer& renderer, float outside, FrameLights& lights) const;
    /** Hands the renderer the kMaxPointLights lights nearest the player in z; reorders `lights`. */
    void applyLights(engine::Renderer& renderer, FrameLights& lights) const;
    /** Submits the runner at the feet blended by `alpha`, and the kitten beside them. */
    void submitActors(engine::Renderer& renderer, float alpha) const;
    /**
     * Draws the run hud or the state's screen; the orbit walk keeps the hud and hides the
     * screens.
     */
    void drawInterface(engine::Renderer& renderer) const;

    /** The chase camera for where the player stands now: behind and above the floor there. */
    [[nodiscard]] engine::Camera chaseCamera() const noexcept;
    /** Makes the blend start equal the current state, so a teleport is not swept across. */
    void settleBlend() noexcept;
    /** Shifts the world by kRebaseDistance toward +z once the player is that far down -z. */
    void rebaseIfFar() noexcept;
    /**
     * Reseeds the generator, refills the track, resets the player, the rigs, the run's counters
     * and the blend, leaves the orbit walk and prints the seed line. The state is the caller's.
     */
    void loadRun(std::uint32_t seed);
    /** The Running step of update(): input, the move, collisions, the rigs, rebase, camera. */
    void advanceRun(float deltaTime, const PlayInput& input);
    /** distance() in whole metres, clamped to [0, screens::kMaxNumber]. */
    [[nodiscard]] int wholeMeters() const noexcept;

    MeshRegistry meshes_;
    ChunkLibrary chunkLibrary_;
    Kit kit_;
    engine::Font font_; // the interface font

    CharacterRig characterRig_;
    CompanionRig companionRig_;

    CollectibleField collectibles_;
    ObstacleField obstacles_;

    std::vector<const ChunkPrefab*> chunkPool_;
    Generator generator_;
    Track track_;
    Player player_;
    engine::Camera camera_;
    GameState state_{GameState::Menu};
    DifficultyTuning difficultyTuning_;
    SkyTuning skyTuning_;
    LightTuning lightTuning_;
    Inspector inspector_;
    math::Vec3 previousFeet_{};     // player position when the last step started, m
    engine::Camera previousCamera_; // camera_ when the last step started
    float speed_{difficultyTuning_.baseSpeed};
    float runTime_{0.0F};
    float timeOfDay_{0.0F};     // 0 midnight to 1, 0.5 noon
    float rebasedMeters_{0.0F}; // m shifted so far this run; distance() adds it
    int bestDistance_{0};       // whole m, the best finished run
    bool newBest_{false};       // the run that just ended raised bestDistance_
    bool quitRequested_{false};
    bool ghost_{false};
};

} // namespace game
