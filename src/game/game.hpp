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

enum class GameState : std::uint8_t {
    Running,
    GameOver,
};

class Game {
public:
    static constexpr math::Vec3 kBoxMeshSize{math::Vec3(0.6F, 0.606F, 0.62F)};
    static constexpr float kFarPlane{80.0F};
    static constexpr uint32_t kDefaultSeed{42};
    static constexpr float kMaxStep{0.3F};
    static constexpr math::Vec3 kRunningClearColor{math::Vec3(0.16F, 0.17F, 0.20F)};
    static constexpr math::Vec3 kGameOverClearColor{math::Vec3(0.30F, 0.12F, 0.12F)};
    static constexpr float kCameraHeight{2.5F}; // eye y
    static constexpr float kCameraBack{3.0F};   // eye z offset behind the player
    static constexpr float kLookAtHeight{1.1F}; // target y
    static constexpr float kLookAhead{8.0F};    // target z offset ahead of the player

    [[nodiscard]] static std::optional<Game> create(const std::filesystem::path& assetRoot,
                                                    std::uint32_t seed = kDefaultSeed);

    Game(const Game&) = delete;
    Game(Game&&) noexcept = default;

    Game& operator=(const Game&) = delete;
    Game& operator=(Game&&) noexcept = default;

    ~Game() = default;

    void update(float deltaTime, const Input& input);
    void render(engine::Renderer& renderer) const;

    [[nodiscard]] const Track& track() const noexcept;
    [[nodiscard]] const Player& player() const noexcept;
    [[nodiscard]] const engine::Camera& camera() const noexcept;
    [[nodiscard]] GameState state() const noexcept;
    [[nodiscard]] float runTime() const noexcept;
    [[nodiscard]] float distance() const noexcept;
    [[nodiscard]] float speed() const noexcept;
    [[nodiscard]] std::uint32_t seed() const noexcept;
    [[nodiscard]] bool debugDraw() const noexcept;

    void startRun(std::uint32_t seed);
    void endRun();
    void restart();

private:
    explicit Game(engine::Mesh boxMesh, engine::Mesh floorTileAMesh, engine::Mesh floorTileBMesh,
                  engine::Mesh unitCubeMesh, ChunkLibrary chunkLibrary, std::uint32_t seed, Kit kit,
                  Hud hud);

    [[nodiscard]] const engine::Mesh* meshFor(std::string_view assetName) const noexcept;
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
