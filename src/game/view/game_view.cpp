#include "game/view/game_view.hpp"

#include "engine/math/transform.hpp"
#include "engine/render/renderer.hpp"
#include "engine/render/scene.hpp"
#include "game/play/collectibles.hpp"
#include "game/play/obstacles.hpp"
#include "game/view/screens.hpp"
#include "game/world/aabb.hpp"
#include "game/world/daylight.hpp"
#include "game/world/sky.hpp"
#include "game/world/track.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace game {

static_assert(Game::kMaxMeters <= screens::kMaxNumber, "the screens must show every distance");

namespace {

/** The gather cap: lights past it are dropped. */
constexpr std::size_t kMaxSceneLights{Track::kChunkCount * 24};

/** The point lights of one frame, gathered before the nearest are kept. */
struct FrameLights {
    std::array<engine::PointLight, kMaxSceneLights> lights{};
    std::size_t count{0}; // filled so far
};

/** Submits each part's mesh with its matrix; `meshIds` and `pose` are indexed alike. */
template <std::size_t N>
void submitParts(engine::Renderer& renderer, const MeshRegistry& meshes,
                 const std::array<AssetId, N>& meshIds, const std::array<math::Mat4, N>& pose) {
    for (std::size_t i = 0; i < N; ++i) {
        renderer.submitMesh(meshes.mesh(meshIds[i]), pose[i]);
    }
}

/**
 * Submits the live pickups, then the pops of the ones just taken, which travel with a player
 * drawn at `playerZ`.
 */
void submitCollectibles(engine::Renderer& renderer, const MeshRegistry& meshes,
                        const CollectibleField& collectibles, float playerZ) {
    for (const Collectible& item : collectibles.items()) {
        if (!item.live) {
            continue;
        }
        const math::Mat4 transform = collectibles.transformOf(item);
        renderer.submitMesh(meshes.mesh(collectibles.mesh()), transform);
    }
    for (const CollectibleField::Pop& pop : collectibles.pops()) {
        renderer.submitMesh(meshes.mesh(pop.mesh), CollectibleField::transformOf(pop, playerZ));
    }
}

/**
 * Appends the point light of `asset`, if it has one, placed by `model`; drops it when
 * `lights` is full.
 */
void gatherLight(const KitAsset& asset, const math::Mat4& model, FrameLights& lights) {
    if (!asset.light || lights.count >= lights.lights.size()) {
        return;
    }
    lights.lights[lights.count++] = {
        .position = math::transformPoint(model, asset.light->offset),
        .color = asset.light->color,
        .radius = asset.light->radius,
    };
}

/** Submits the live obstacles and appends the lights of the ones that carry one. */
void submitObstacles(engine::Renderer& renderer, const MeshRegistry& meshes,
                     const ObstacleField& obstacles, FrameLights& lights) {
    for (const Obstacle& obstacle : obstacles.items()) {
        if (!obstacle.live) {
            continue;
        }
        const math::Mat4 transform = ObstacleField::transformOf(obstacle);
        renderer.submitMesh(meshes.mesh(obstacles.specOf(obstacle).asset->index), transform);
        gatherLight(*obstacles.specOf(obstacle).asset, transform, lights);
    }
}

/** Sets the sky, the fog and the post settings; the orbit walk gets no fog and no post. */
void applyAtmosphere(const Game& game, engine::Renderer& renderer, const SkyState& sky) {
    if (game.inspector().active()) { // the orbit walk looks at the scene as it is
        renderer.setAtmosphere({.sky = sky.colors});
        return;
    }
    // The look of the state the game came from, blended into this one's as the change arrives.
    const float arrived = math::smoothstep(game.transition());
    renderer.setAtmosphere({
        .sky = sky.colors,
        .fogStart = GameView::kFogStart,
        .fogEnd = GameView::kFogEnd,
        .post = engine::mix(GameView::postOf(game.previousState(), game.postTuning()),
                            GameView::postOf(game.state(), game.postTuning()), arrived),
    });
}

/** Where a state's interface goes when it is away: the run hud up, a screen's panel left. */
math::Vec2 slideOf(GameState state) noexcept {
    return state == GameState::Running ? math::Vec2(0.0F, screens::kRunSlide)
                                       : math::Vec2(-screens::kPanelSlide, 0.0F);
}

/**
 * Hands the renderer the kMaxPointLights lights nearest `playerZ` in z; reorders `lights`.
 */
void applyLights(engine::Renderer& renderer, FrameLights& lights, float playerZ) {
    const std::size_t kept = std::min(lights.count, engine::Renderer::kMaxPointLights);
    if (kept < lights.count) {
        std::nth_element(
            lights.lights.begin(), lights.lights.begin() + static_cast<std::ptrdiff_t>(kept),
            lights.lights.begin() + static_cast<std::ptrdiff_t>(lights.count),
            [playerZ](const engine::PointLight& a, const engine::PointLight& b) {
                return std::fabs(a.position.z - playerZ) < std::fabs(b.position.z - playerZ);
            });
    }
    renderer.setPointLights({lights.lights.data(), kept});
}

/**
 * Submits every chunk placement, sets one brightness zone per slot and appends the placements'
 * lights to `lights`. `outside` is the sky's light level, 0 to 1.
 */
void submitChunks(const Game& game, engine::Renderer& renderer, const MeshRegistry& meshes,
                  float outside, FrameLights& lights) {
    std::array<engine::BrightnessZone, Track::kChunkCount> zones{};
    std::size_t zoneCount{0};

    LightTuning lightTuning = game.lightTuning();
    lightTuning.outside *= outside;

    for (const PlacedChunk& chunk : game.track().chunks()) {
        if (chunk.prefab == nullptr) {
            continue;
        }

        for (const Placement& p : chunk.prefab->placements) {
            if (p.kitAsset == nullptr) {
                continue;
            }
            const engine::Mesh& mesh = meshes.mesh(p.kitAsset->index);
            const math::Vec3 pos(p.position.x, chunk.baseY + p.position.y,
                                 chunk.zEnd() + p.position.z);
            const math::Mat4 modelMatrix = math::translate(pos) *
                                           math::rotateY(math::radians(p.rotY)) *
                                           math::scale(math::Vec3(p.scale, p.scale, p.scale));
            renderer.submitMesh(mesh, modelMatrix);

            gatherLight(*p.kitAsset, modelMatrix, lights);
        }

        zones[zoneCount++] = {
            .zStart = chunk.zStart,
            .zEnd = chunk.zEnd(),
            .value = daylightLevel(chunk.prefab->daylightFactor, lightTuning),
        };
    }

    renderer.setBrightnessZones({zones.data(), zoneCount});
}

/** Submits the runner at the feet blended by `alpha`, and the kitten beside them. */
void submitActors(const Game& game, engine::Renderer& renderer, const MeshRegistry& meshes,
                  float alpha) {
    const math::Vec3 feet = game.feet(alpha);
    const RunnerRig& runner = game.runnerRig();
    submitParts(renderer, meshes, runner.meshes(), runner.pose(feet));

    // The kitten keeps its place beside the blended feet, on the floor under itself.
    const KittenRig& kitten = game.kittenRig();
    const float kittenZ = feet.z + kitten.offsetZ();
    submitParts(renderer, meshes, kitten.meshes(),
                kitten.pose(game.track().floorAt(kittenZ), kittenZ));
}

/**
 * Submits the player box and every live obstacle box as wireframes of `wireCube`, the unit
 * cube, while the orbit walk is active and shows them.
 */
void submitWireframes(const Game& game, engine::Renderer& renderer, const engine::Mesh& wireCube) {
    if (!game.inspector().active() || !game.inspector().wireframes()) {
        return;
    }

    // The unit cube moved to the box's least corner and stretched to its size.
    const auto wire = [&](const Aabb& box) {
        renderer.submitWireframe(wireCube,
                                 math::translate(box.min) * math::scale(box.max - box.min));
    };
    wire(game.player().box());

    for (const Obstacle& obstacle : game.obstacles().items()) {
        if (!obstacle.live) {
            continue;
        }
        wire(obstacle.box);
    }
}

/** Draws the interface of `state` at its resting place: the run hud, or a screen's panel. */
void drawScreen(const Game& game, engine::Renderer& renderer, const engine::Font& font,
                GameState state) {
    switch (state) {
    case GameState::Menu:
        screens::drawMenu(renderer, font, game.bestDistance());
        break;
    case GameState::Paused:
        screens::drawPause(renderer, font, game.wholeMeters(), game.score());
        break;
    case GameState::GameOver:
        screens::drawGameOver(renderer, font, game.wholeMeters(), game.score(), game.bestDistance(),
                              game.newBest());
        break;
    case GameState::Running:
        screens::drawRunHud(renderer, font, game.wholeMeters(), game.score());
        break;
    }
}

/**
 * Draws the state's interface sliding in by game.transition() and the one it came from sliding
 * out, then Mint's corner, which stays where it is. The orbit walk keeps the run hud and hides
 * the screens.
 */
void drawInterface(const Game& game, engine::Renderer& renderer, const engine::Font& font) {
    const GameState state = game.state();
    const GameState previous = game.previousState();

    if (game.inspector().active()) {
        // The orbit walk looks at the scene, not at a screen: no panel and no slide. A stopped
        // run keeps its run hud.
        if (state != GameState::Menu) {
            drawScreen(game, renderer, font, GameState::Running);
        }
        return;
    }

    // The interface the game came from slides off its edge while this state's slides in. A
    // retry is the one cut: the game-over panel's numbers are the old run's and are gone.
    const float arrived = math::smoothstep(game.transition());
    const bool retry = previous == GameState::GameOver && state == GameState::Running;
    const bool leaving = arrived < 1.0F && previous != state && !retry;
    const auto slid = [&](GameState which, float away) {
        const math::Vec2 slide = slideOf(which);
        renderer.setUiOffset(math::Vec2(slide.x * away, slide.y * away));
        drawScreen(game, renderer, font, which);
    };
    // The run hud first, whichever way it goes: quads draw in submit order, and a panel lies
    // over it.
    if (leaving && previous == GameState::Running) {
        slid(previous, arrived);
    }
    slid(state, 1.0F - arrived);
    if (leaving && previous != GameState::Running) {
        slid(previous, arrived);
    }
    renderer.setUiOffset(math::Vec2(0.0F, 0.0F));

    // Mint's corner, last: what the narrator has up, in the screen's accent. One size on a
    // screen and in a run, where it shares the top of the picture with the run hud.
    if (const StoryLine* line = game.speech(); line != nullptr) {
        screens::drawSpeech(renderer, font, line->face, line->text,
                            state == GameState::GameOver ? screens::kCoral : screens::kTeal);
    }
}

} // namespace

std::optional<GameView> GameView::create(const std::filesystem::path& assetRoot, const Kit& kit) {
    std::optional<MeshRegistry> meshes = MeshRegistry::load(kit, assetRoot);
    if (!meshes) {
        return std::nullopt; // MeshRegistry::load printed the reason
    }

    const std::optional<engine::Font> font = engine::Font::load(assetRoot / "fonts/ui.txt");
    if (!font) {
        return std::nullopt; // engine::Font::load printed the reason
    }

    return GameView{std::move(*meshes), *font};
}

void GameView::render(const Game& game, engine::Renderer& renderer, float alpha) const {
    const SkyState sky = skyAt(game.timeOfDay());
    applyAtmosphere(game, renderer, sky);

    // The chunks and the obstacles both add lights; the nearest are picked once both have.
    FrameLights lights;
    submitChunks(game, renderer, meshes_, sky.outside, lights);
    submitObstacles(renderer, meshes_, game.obstacles(), lights);
    applyLights(renderer, lights, game.player().z());

    submitActors(game, renderer, meshes_, alpha);
    submitCollectibles(renderer, meshes_, game.collectibles(), game.feet(alpha).z);

    drawInterface(game, renderer, font_);
    submitWireframes(game, renderer, wireCube_);
}

engine::PostSettings GameView::postOf(GameState state, const engine::PostSettings& run) noexcept {
    // The menu shows the scene as a run does: its panel carries the text, and the runner
    // beside it should not stand in the dark.
    if (state == GameState::Running || state == GameState::Menu) {
        return run;
    }
    engine::PostSettings screen = state == GameState::GameOver ? kGameOverPost : kPausePost;
    screen.outline = run.outline;
    screen.outlineStart = run.outlineStart;
    screen.outlineEnd = run.outlineEnd;
    return screen;
}

GameView::GameView(MeshRegistry meshes, engine::Font font)
    : meshes_{std::move(meshes)}, font_{font} {}

} // namespace game
