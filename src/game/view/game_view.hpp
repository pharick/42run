#pragma once

#include "engine/data/primitives.hpp"
#include "engine/gpu/mesh.hpp"
#include "engine/render/font.hpp"
#include "engine/render/scene.hpp"
#include "game/game.hpp"
#include "game/view/mesh_registry.hpp"
#include "game/world/kit.hpp"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <span>

namespace engine {
class Renderer;
} // namespace engine

namespace game {

/**
 * Draws a Game: owns the kit's meshes, the interface font and the cube of the collider boxes,
 * and decides what a frame looks like: the fog, the post settings behind each state, which
 * lights are kept. Reads the game through its public interface and never changes it.
 */
class GameView {
public:
    static constexpr float kFogStart{35.0F}; // m from the eye
    static constexpr float kFogEnd{75.0F};   // m, under Game::kFarPlane
    static_assert(kFogEnd < Game::kFarPlane, "nothing may reach the clip plane unfogged");

    /**
     * Behind the pause: the run's picture a little darker and calmer. The panel carries the
     * text (M4.17c), so the scene only has to step back, not to go gray. The outline is not a
     * screen's own: postOf gives it the run's, from the tuning.
     */
    static constexpr engine::PostSettings kScreenPost{
        .vignette = 0.7F,
        .saturation = 0.9F,
        .contrast = 1.05F,
        .tint = math::Vec3(0.7F, 0.7F, 0.7F),
    };
    /** Behind the game over: darker, half its colour gone, and a little red. No outline here. */
    static constexpr engine::PostSettings kGameOverPost{
        .vignette = 0.8F,
        .saturation = 0.5F,
        .contrast = 1.05F,
        .tint = math::Vec3(0.66F, 0.5F, 0.5F),
    };

    /**
     * Loads the mesh of every asset of `kit` and the interface font from under `assetRoot`.
     * `kit` must be the kit of the game this view draws: an AssetId is a position in it. Prints
     * the reason and returns nullopt on failure. Needs a current GL context.
     */
    [[nodiscard]] static std::optional<GameView> create(const std::filesystem::path& assetRoot,
                                                        const Kit& kit);

    GameView(const GameView&) = delete;
    GameView(GameView&&) noexcept = default;

    GameView& operator=(const GameView&) = delete;
    GameView& operator=(GameView&&) noexcept = default;

    ~GameView() = default;

    /**
     * Submits one frame of `game`: the chunks, the obstacles, the runner and the kitten, the
     * pickups, the distance and score (not on the menu), the state's screen and what Mint says
     * (neither while inspecting) and the orbit walk's collider boxes. Behind a screen the post
     * pass darkens the picture so the text reads. The runner and the kitten stand at the feet
     * blended by `alpha`: 0 where the last step started, 1 where it ended. Never allocates.
     */
    void render(const Game& game, engine::Renderer& renderer, float alpha = 1.0F) const;

    /**
     * The post settings behind `state` for a run that looks like `run` (Game::postTuning()):
     * `run` itself in a run and on the menu, where the runner stands in the picture; behind
     * the pause kScreenPost and behind the game over kGameOverPost, each with the three
     * outline fields of `run`, so the line does not jump when a screen comes.
     */
    [[nodiscard]] static engine::PostSettings postOf(GameState state,
                                                     const engine::PostSettings& run) noexcept;

private:
    explicit GameView(MeshRegistry meshes, engine::Font font);

    /**
     * Submits every chunk placement, sets one brightness zone per slot and appends the
     * placements' lights to `lights` at `count`. `outside` is the sky's light level, 0 to 1.
     */
    void submitChunks(const Game& game, engine::Renderer& renderer, float outside,
                      std::span<engine::PointLight> lights, std::size_t& count) const;
    /** Submits the runner at the feet blended by `alpha`, and the kitten beside them. */
    void submitActors(const Game& game, engine::Renderer& renderer, float alpha) const;
    /** Draws the interface of `state` at its resting place: the run hud, or a screen's panel. */
    void drawScreen(const Game& game, engine::Renderer& renderer, GameState state) const;
    /**
     * Draws the state's interface sliding in by game.transition() and the one it came from
     * sliding out, then Mint's corner, which stays where it is. The orbit walk keeps the hud
     * and hides the screens.
     */
    void drawInterface(const Game& game, engine::Renderer& renderer) const;
    /**
     * Submits the player box and every live obstacle box as wireframes, while the orbit walk is
     * active and shows them.
     */
    void submitWireframes(const Game& game, engine::Renderer& renderer) const;

    MeshRegistry meshes_;
    engine::Font font_;                         // the interface font
    engine::Mesh wireCube_{engine::unitCube()}; // spans 0 to 1; drawn as each collider box
};

} // namespace game
