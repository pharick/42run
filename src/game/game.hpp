#pragma once

#include "engine/camera.hpp"
#include "engine/mesh.hpp"
#include "engine/renderer.hpp"
#include "game/difficulty.hpp"
#include "game/generator.hpp"
#include "game/hud.hpp"
#include "game/input.hpp"
#include "game/kit.hpp"
#include "game/player.hpp"
#include "game/track.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string_view>
#include <vector>

namespace game {

/** Running until a collision; GameOver until a restart. */
enum class GameState : std::uint8_t {
    Running,
    GameOver,
};

/**
 * The whole runner: owns the meshes, kit, chunk library, generator, track, player, HUD and camera.
 * Per frame: update(dt, input) then render(renderer). A run ends on a collision and restarts with
 * the next seed on `restart`. Prints the seed line and the game-over line on std::cout.
 */
class Game {
public:
    /** box.obj bounds in m; the player box is scaled from this to Player::kSize. */
    static constexpr math::Vec3 kBoxMeshSize{math::Vec3(0.6F, 0.606F, 0.62F)};
    static constexpr float kFarPlane{80.0F}; // m
    static constexpr uint32_t kDefaultSeed{42};
    static constexpr float kMaxStep{0.3F}; // m per collision sub-step
    static constexpr math::Vec3 kRunningClearColor{math::Vec3(0.16F, 0.17F, 0.20F)};
    static constexpr math::Vec3 kGameOverClearColor{math::Vec3(0.30F, 0.12F, 0.12F)};
    static constexpr float kCameraHeight{2.5F}; // eye y
    static constexpr float kCameraBack{3.0F};   // eye z offset behind the player
    static constexpr float kLookAtHeight{1.1F}; // target y
    static constexpr float kLookAhead{8.0F};    // target z offset ahead of the player

    /**
     * Loads every asset under `assetRoot` (meshes, kit, chunks, HUD) and starts the first run with
     * `seed`. Prints the reason and returns nullopt on failure. Needs a current GL context.
     */
    [[nodiscard]] static std::optional<Game> create(const std::filesystem::path& assetRoot,
                                                    std::uint32_t seed = kDefaultSeed);

    Game(const Game&) = delete;
    Game(Game&&) noexcept = default;

    Game& operator=(const Game&) = delete;
    Game& operator=(Game&&) noexcept = default;

    ~Game() = default;

    /**
     * Advances the run by `deltaTime` seconds: player input, speed from the difficulty curve, the
     * move split into sub-steps of at most kMaxStep with a collision test after each, then the
     * camera. Handles restart and the debug toggle in any state. Never allocates.
     */
    void update(float deltaTime, const Input& input);
    /** Submits chunks, player and HUD; with debugDraw() also the collision boxes as wireframes. */
    void render(engine::Renderer& renderer) const;

    [[nodiscard]] const Track& track() const noexcept;
    [[nodiscard]] const Player& player() const noexcept;
    [[nodiscard]] const engine::Camera& camera() const noexcept;
    [[nodiscard]] GameState state() const noexcept;
    /** Seconds of the current run. */
    [[nodiscard]] float runTime() const noexcept;
    /** Metres run, -player z. */
    [[nodiscard]] float distance() const noexcept;
    /** Current run speed, m/s. */
    [[nodiscard]] float speed() const noexcept;
    [[nodiscard]] std::uint32_t seed() const noexcept;
    [[nodiscard]] bool debugDraw() const noexcept;

    /** Reseeds the generator, refills the track, resets the player and prints the seed line. */
    void startRun(std::uint32_t seed);
    /** Switches to GameOver and prints the game-over line; a no-op when already over. */
    void endRun();
    /** startRun with the current seed + 1. */
    void restart();

private:
    explicit Game(engine::Mesh boxMesh, engine::Mesh floorTileAMesh, engine::Mesh floorTileBMesh,
                  engine::Mesh unitCubeMesh, ChunkLibrary chunkLibrary, std::uint32_t seed, Kit kit,
                  Hud hud);

    /** The mesh for a kit asset name, or null when it has none yet (M3.1 replaces this). */
    [[nodiscard]] const engine::Mesh* meshFor(std::string_view assetName) const noexcept;
    /** The chunk under the player and the one ahead; either may be null. */
    [[nodiscard]] std::array<const PlacedChunk*, 2> nearbyChunks() const noexcept;

    engine::Mesh boxMesh_;
    engine::Mesh floorTileMeshA_;
    engine::Mesh floorTileMeshB_;
    engine::Mesh unitCubeMesh_;

    Kit kit_;
    ChunkLibrary chunkLibrary_;
    std::vector<const ChunkPrefab*> chunkPool_;
    Generator generator_;
    Hud hud_;
    Track track_;
    Player player_;
    engine::Camera camera_;
    GameState state_{GameState::Running};
    Difficulty difficulty_{};
    float speed_{difficulty_.baseSpeed};
    float runTime_{0.0F};
    bool debugDraw_{false};
};

} // namespace game
