#pragma once

#include "engine/camera.hpp"
#include "engine/mesh.hpp"
#include "engine/renderer.hpp"
#include "game/input.hpp"
#include "game/player.hpp"
#include "game/track.hpp"

#include <cstdint>
#include <filesystem>
#include <optional>

namespace game {

enum class GameState : std::uint8_t {
    Running,
    GameOver,
};

class Game {
public:
    static constexpr math::Vec3 kBoxMeshSize{math::Vec3(0.6F, 0.606F, 0.62F)};
    static constexpr float kTileSize{2.0F};
    static constexpr int kTilesPerChunk{6};
    static constexpr float kSpeed{8.0F}; // units per second
    static constexpr float kFarPlane{80.0F};

    [[nodiscard]] static std::optional<Game> create(const std::filesystem::path& assetRoot);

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

    void endRun();
    void restart();

private:
    explicit Game(engine::Mesh boxMesh, engine::Mesh floorTileAMesh, engine::Mesh floorTileBMesh);

    engine::Mesh boxMesh_;
    engine::Mesh floorTileMeshA_;
    engine::Mesh floorTileMeshB_;

    Track track_;
    Player player_;
    engine::Camera camera_;
    GameState state_{GameState::Running};
    float runTime_{0.0F};
};

} // namespace game
