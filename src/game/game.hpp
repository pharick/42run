#pragma once

#include "engine/camera/camera.hpp"
#include "engine/mesh/mesh.hpp"
#include "engine/renderer/renderer.hpp"

#include <cstdint>
#include <filesystem>
#include <optional>

namespace game {

enum class GameState : std::uint8_t {
    Running,
    GameOver,
};

struct Input {
    bool left{false};
    bool right{false};
    bool jump{false};
    bool restart{false};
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

    [[nodiscard]] const engine::Camera& camera() const noexcept;
    [[nodiscard]] GameState state() const noexcept;
    [[nodiscard]] float runTime() const noexcept;

    void endRun();
    void restart();

private:
    explicit Game(engine::Mesh deskMesh);

    engine::Mesh deskMesh_;
    engine::Camera camera_;
    GameState state_{GameState::Running};
    float runTime_{0.0F};
};

} // namespace game
