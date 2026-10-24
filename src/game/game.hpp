#pragma once

#include "engine/camera.hpp"
#include "engine/mesh.hpp"
#include "engine/renderer.hpp"
#include "game/input.hpp"
#include "game/player.hpp"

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
    [[nodiscard]] static std::optional<Game> create(const std::filesystem::path& assetRoot);

    Game(const Game&) = delete;
    Game(Game&&) noexcept = default;

    Game& operator=(const Game&) = delete;
    Game& operator=(Game&&) noexcept = default;

    ~Game() = default;

    void update(float deltaTime, const Input& input);
    void render(engine::Renderer& renderer) const;

    [[nodiscard]] const Player& player() const noexcept;
    [[nodiscard]] const engine::Camera& camera() const noexcept;
    [[nodiscard]] GameState state() const noexcept;
    [[nodiscard]] float runTime() const noexcept;

    void endRun();
    void restart();

private:
    explicit Game(engine::Mesh boxMesh, engine::Mesh floorTileMesh);

    engine::Mesh boxMesh_;
    engine::Mesh floorTileMesh_;

    Player player_;
    engine::Camera camera_;
    GameState state_{GameState::Running};
    float runTime_{0.0F};
};

} // namespace game
