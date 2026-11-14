// M2.1: game::Game skeleton. State machine and run time are pure logic; create() and render()
// go through support/fake_gl.hpp (Mesh upload, Renderer draw calls) with the real assets/ copy.

#include "engine/camera.hpp"
#include "engine/frame_timer.hpp"
#include "engine/math/mat4.hpp"
#include "engine/math/transform.hpp"
#include "engine/math/vec.hpp"
#include "engine/renderer.hpp"
#include "game/character.hpp"
#include "game/chunk.hpp"
#include "game/collectibles.hpp"
#include "game/companion.hpp"
#include "game/daylight.hpp"
#include "game/difficulty.hpp"
#include "game/game.hpp"
#include "game/hud.hpp"
#include "game/input.hpp"
#include "game/inspector.hpp"
#include "game/kit.hpp"
#include "game/lane_occupancy.hpp"
#include "game/obstacles.hpp"
#include "game/pattern.hpp"
#include "game/player.hpp"
#include "game/screens.hpp"
#include "game/sky.hpp"
#include "game/tags.hpp"
#include "game/track.hpp"
#include "game/tuning.hpp"
#include "platform/fs/fs.hpp"
#include "support/alloc_counter.hpp"
#include "support/fake_gl.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using engine::FrameStats;
using engine::Renderer;
using game::CharacterRig;
using game::CompanionRig;
using game::Game;
using game::GameState;
using game::Hud;
using game::Input;
using game::Obstacle;
using game::ObstacleField;
using game::PlayerState;

namespace {

using fakegl::g;

// ------------------------------------------------------------------ helpers
constexpr float kDt = 1.0F / 60.0F;

// The key that starts, resumes and retries, and the one that pauses and goes back.
constexpr Input kConfirm{.menu = {.confirm = true}};
// Escape as main maps it: the run's pause, and the pause's and the inspector's way back.
constexpr Input kEscape{.menu = {.resume = true}, .play = {.pause = true}};
// Q: out of the game, from any screen.
constexpr Input kQ{.menu = {.back = true}};

// A game as Game::create leaves it: on the menu, the first run loaded behind it. Game and
// Renderer are move-only without default constructors, so no value_or: abort on the failure
// path instead of leaving an unchecked optional access for clang-tidy to flag.
Game makeMenuGame(std::uint32_t seed = Game::kDefaultSeed) {
    std::optional<Game> game = Game::create(platform::fs::assetRoot(), seed);
    if (!game) {
        std::abort();
    }
    return std::move(*game);
}

// The run of `game` started from the menu, as the player's Enter does: a zero-length step, so
// nothing has moved yet.
Game started(Game game) {
    game.update(0.0F, kConfirm);
    if (game.state() != GameState::Running) {
        std::abort();
    }
    return game;
}

// A game with its first run under way: what every test of the run itself starts from.
Game makeGame() {
    return started(makeMenuGame());
}

Game makeGame(std::uint32_t seed) {
    return started(makeMenuGame(seed));
}

Game makeGame(std::uint32_t seed, const game::GameTuning& tuning) {
    std::optional<Game> game = Game::create(platform::fs::assetRoot(), seed, tuning);
    if (!game) {
        std::abort();
    }
    return started(std::move(*game));
}

// The asset root's tuning.txt: what Game::create(assetRoot, seed) loads. Since M3.7e the
// patterns live only there, so a GameTuning{} has none and spawns nothing.
game::GameTuning shippedTuning() {
    std::optional<game::GameTuning> tuning =
        game::loadTuning(fs::path(platform::fs::assetRoot()) / "tuning.txt");
    if (!tuning) {
        std::abort();
    }
    return *tuning;
}

// The light Game::render uses this frame: `light` with its outside level scaled by the sky's at
// the game's time of day (M4.10b), in the same two steps so the floats are bit for bit equal.
game::LightTuning lightAt(const Game& game, game::LightTuning light) {
    light.outside *= game::skyAt(game.timeOfDay()).outside;
    return light;
}

// How many characters of `text` Hud::drawText has a mesh for: capitals and digits.
// How many quads Font::draw queues for `text`: one per character but the spaces (M4.17c).
int inked(std::string_view text) {
    return static_cast<int>(text.size() - static_cast<std::size_t>(std::ranges::count(text, ' ')));
}

Renderer makeRenderer() {
    std::optional<Renderer> renderer = Renderer::create(platform::fs::assetRoot());
    if (!renderer) {
        std::abort();
    }
    return std::move(*renderer);
}

// A digit buffer for Hud::digitsOf when only the count matters.
std::array<int, Hud::kMaxDigits>& scratchDigits() {
    static std::array<int, Hud::kMaxDigits> digits{};
    return digits;
}

// zStart of the nearest slot: the chunk behind the player.
float backZ(const game::Track& track) {
    float back = -1.0e9F;
    for (const game::PlacedChunk& c : track.chunks()) {
        back = std::max(back, c.zStart);
    }
    return back;
}

void advance(Game& game, int frames, const Input& input = Input{}) {
    for (int i = 0; i < frames; ++i) {
        game.update(kDt, input);
    }
}

// One recorded draw of the fake GL: its model matrix and the VAO it was drawn with.
struct Draw {
    math::Mat4 matrix;
    GLuint vao{0};
};

math::Vec3 translationOf(const math::Mat4& m) {
    return math::Vec3(m.at(0, 3), m.at(1, 3), m.at(2, 3));
}

// The draws standing on the player's feet: every pivot in a box around the runner's body, 0.4 m
// to each side, a stride before and behind, from just above the floor to above the head. Floor
// tiles and lane obstacles sit on the floor and never qualify, and the cat stands 0.65 m to the
// left; the fifteen rig parts always do (the lowest pivot is an ankle, 8.5 cm up).
std::vector<Draw> drawsAtFeet(math::Vec3 feet) {
    std::vector<Draw> out;
    for (std::size_t i = 0; i < g.modelMatrices.size() && i < g.drawVaos.size(); ++i) {
        const math::Vec3 t = translationOf(g.modelMatrices[i]);
        if (std::fabs(t.x - feet.x) < 0.4F && std::fabs(t.z - feet.z) < 0.75F &&
            t.y >= feet.y + 0.05F && t.y <= feet.y + 1.7F) {
            out.push_back({.matrix = g.modelMatrices[i], .vao = g.drawVaos[i]});
        }
    }
    return out;
}

// The draw whose pivot is `at`, allowing `slackY` above it (the bob); null when there is none.
const Draw* findPart(const std::vector<Draw>& draws, math::Vec3 at, float slackY = 0.0F) {
    for (const Draw& d : draws) {
        const math::Vec3 t = translationOf(d.matrix);
        if (std::fabs(t.x - at.x) < 1e-4F && std::fabs(t.z - at.z) < 1e-4F && t.y >= at.y - 1e-4F &&
            t.y <= at.y + slackY + 1e-4F) {
            return &d;
        }
    }
    return nullptr;
}

// The runner's pelvis among `draws`: the pivot over the feet, between the lowest the run rides
// and the standing height.
const Draw* findPelvis(const std::vector<Draw>& draws, math::Vec3 feet) {
    const float lowest = CharacterRig::kRootHeight + CharacterRig::kRideHeight - CharacterRig::kBob;
    return findPart(draws, feet + math::Vec3(0.0F, lowest, 0.0F),
                    CharacterRig::kRootHeight - lowest);
}

// The kitten's draws: every pivot in a box around the point on the floor it is posed at, a body
// length before and behind and narrower than the gap to the runner, whose nearest part is a
// hand 0.3 m away.
std::vector<Draw> catDraws(math::Vec3 catFeet) {
    std::vector<Draw> out;
    for (std::size_t i = 0; i < g.modelMatrices.size() && i < g.drawVaos.size(); ++i) {
        const math::Vec3 t = translationOf(g.modelMatrices[i]);
        if (std::fabs(t.x - catFeet.x) < 0.2F && std::fabs(t.z - catFeet.z) < 0.5F &&
            t.y >= catFeet.y - 1e-3F && t.y <= catFeet.y + 0.6F) {
            out.push_back({.matrix = g.modelMatrices[i], .vao = g.drawVaos[i]});
        }
    }
    return out;
}

// The kitten's hips among `draws`: the pivot over the point it is posed at, between the lowest
// the gallop rides and the height of straight legs. The thighs' pivots are at that height too,
// a hip's width to each side, so x is matched as well.
const Draw* findCatHips(const std::vector<Draw>& draws, math::Vec3 catFeet) {
    const float lowest = CompanionRig::kRootHeight + CompanionRig::kRideHeight - CompanionRig::kBob;
    return findPart(draws, catFeet + math::Vec3(0.0F, lowest, 0.0F),
                    CompanionRig::kRootHeight - lowest);
}

} // namespace

// ------------------------------------------------------------------ type contract
static_assert(!std::is_copy_constructible_v<Game>);
static_assert(std::is_nothrow_move_constructible_v<Game>);
static_assert(std::is_nothrow_move_assignable_v<Game>);
static_assert(std::is_trivially_copyable_v<Input>);

// ------------------------------------------------------------------ create
TEST_CASE("Game::create loads the placeholder scene", "[game][assets]") {
    fakegl::install();
    const fs::path root = platform::fs::assetRoot();

    SECTION("from the real asset root, starting a run") {
        CHECK(Game::create(root).has_value());
        const Game game = makeGame();
        CHECK(game.state() == GameState::Running);
        CHECK(game.runTime() == 0.0F);
        CHECK_FALSE(g.liveVaos.empty()); // owns at least one mesh
    }
    SECTION("fails cleanly when the assets are missing") {
        CHECK_FALSE(Game::create(root / "does_not_exist").has_value());
        CHECK(g.liveVaos.empty());
    }
    SECTION("releases its meshes when destroyed") {
        {
            const std::optional<Game> game = Game::create(root);
            REQUIRE(game.has_value());
        }
        CHECK(g.liveVaos.empty());
    }
}

// ------------------------------------------------------------------ update
TEST_CASE("Game::update advances the run time only while running", "[game][assets]") {
    fakegl::install();
    Game game = makeGame();

    SECTION("accumulates dt frame by frame") {
        advance(game, 3);
        CHECK_THAT(game.runTime(), Catch::Matchers::WithinAbs(3.0 / 60.0, 1e-6));
        advance(game, 57);
        CHECK_THAT(game.runTime(), Catch::Matchers::WithinAbs(1.0, 1e-5));
        CHECK(game.state() == GameState::Running);
    }
    SECTION("lane and jump inputs do not change the state yet (M2.2)") {
        advance(game, 10, Input{.play = {.left = true, .right = true, .jump = true}});
        CHECK(game.state() == GameState::Running);
        CHECK_THAT(game.runTime(), Catch::Matchers::WithinAbs(10.0 / 60.0, 1e-6));
    }
    SECTION("endRun freezes the run time and is idempotent") {
        advance(game, 30);
        const float frozen = game.runTime();
        game.endRun();
        CHECK(game.state() == GameState::GameOver);
        advance(game, 100);
        CHECK(game.runTime() == frozen);
        game.endRun();
        CHECK(game.state() == GameState::GameOver);
        CHECK(game.runTime() == frozen);
    }
}

TEST_CASE("Game restarts only from game over via input, always via restart()", "[game][assets]") {
    fakegl::install();
    Game game = makeGame();
    advance(game, 30);
    const float midRun = game.runTime();
    REQUIRE(midRun > 0.0F);

    SECTION("a stray restart press mid-run is ignored") {
        game.update(kDt, Input{.menu = {.confirm = true}});
        CHECK(game.state() == GameState::Running);
        CHECK_THAT(game.runTime(),
                   Catch::Matchers::WithinAbs(static_cast<double>(midRun + kDt), 1e-6));
    }
    SECTION("restart input in game over starts a fresh run") {
        game.endRun();
        advance(game, 10); // sitting on the game-over screen
        game.update(kDt, Input{.menu = {.confirm = true}});
        CHECK(game.state() == GameState::Running);
        // The restart frame itself may or may not count; the next ones must.
        CHECK(game.runTime() <= kDt + 1e-6F);
        advance(game, 5);
        CHECK(game.runTime() > 4.0F * kDt);
        CHECK(game.runTime() < 7.0F * kDt);
    }
    SECTION("restart() resets from either state") {
        game.restart();
        CHECK(game.state() == GameState::Running);
        CHECK(game.runTime() == 0.0F);

        advance(game, 5);
        game.endRun();
        game.restart();
        CHECK(game.state() == GameState::Running);
        CHECK(game.runTime() == 0.0F);
    }
}

// ------------------------------------------------------------------ render
TEST_CASE("Game::render submits the placeholder grid without touching state", "[game][assets]") {
    fakegl::install();
    Renderer renderer = makeRenderer();
    Game game = makeGame();
    advance(game, 10);
    const float before = game.runTime();

    const Game& constGame = game; // render is const: it must compile on a const reference
    renderer.beginFrame(1280, 720, constGame.camera());
    constGame.render(renderer);
    const FrameStats stats = renderer.endFrame();

    // The kit chunks' placements plus the character's fifteen parts; every mesh switch is one VAO
    // bind.
    CHECK(stats.submitted >= 2 + 15);
    CHECK(stats.hudElements == 3); // "0 m" and the score "0"
    // One draw per item, and a second one for each mesh with a blended tail (M4.12): the run
    // opens in the entrance chunk, behind glass walls.
    CHECK(stats.blendedDraws > 0);
    CHECK(stats.drawCalls == stats.submitted + stats.blendedDraws + stats.hudElements);
    CHECK(stats.vaoBinds >= 9 + 2 + 2); // the character's nine meshes, two tiles, two HUD glyphs
    CHECK(stats.vaoBinds <= stats.drawCalls);
    CHECK(g.drawCalls == stats.drawCalls);
    CHECK(game.runTime() == before);
    CHECK(game.state() == GameState::Running);

    SECTION("fifteen draws are the character, hung from the player's feet") {
        // The renderer sorts draws by mesh, so the parts are found by where they stand: the
        // pelvis pivot is the hips, at the player's x and z, kRootHeight above the feet less
        // what the run rides low by; the other fourteen hang from it, socket by socket
        // (test_character walks that tree).
        const math::Vec3 feet = game.player().position();
        REQUIRE(g.modelMatrices.size() == g.drawVaos.size()); // one upload per draw
        const std::vector<Draw> parts = drawsAtFeet(feet);
        REQUIRE(parts.size() == CharacterRig::kPartCount);
        const Draw* pelvis = findPelvis(parts, feet);
        REQUIRE(pelvis != nullptr);
        const math::Vec3 hips = translationOf(pelvis->matrix);
        CHECK(hips.y < feet.y + CharacterRig::kRootHeight); // ten frames in, the run is on

        // Facing -z: the model's +x axis is mirrored, and its +z axis points down the track,
        // tipped by the run's forward lean.
        CHECK_THAT(pelvis->matrix.at(0, 0), Catch::Matchers::WithinAbs(-1.0, 1e-5));
        CHECK(pelvis->matrix.at(2, 2) < -0.9F);

        // The thighs hang from the hips, which the lean turns about and does not move (the
        // turn mirrors x).
        const Draw* legL = findPart(parts, hips + math::Vec3(0.1F, 0.0F, 0.0F));
        const Draw* legR = findPart(parts, hips + math::Vec3(-0.1F, 0.0F, 0.0F));
        REQUIRE(legL != nullptr);
        REQUIRE(legR != nullptr);

        // Nine meshes for fifteen parts: the pelvis, the chest and the head once, and the six
        // limb meshes twice each, left and right.
        CHECK(legL->vao == legR->vao);
        std::map<GLuint, int> uses;
        for (const Draw& d : parts) {
            ++uses[d.vao];
        }
        CHECK(uses.size() == 9);
        CHECK(uses[pelvis->vao] == 1);
        CHECK(uses[legL->vao] == 2);
        CHECK(std::ranges::count_if(uses, [](const auto& use) { return use.second == 1; }) == 3);
        CHECK(std::ranges::count_if(uses, [](const auto& use) { return use.second == 2; }) == 6);
    }
    SECTION("the character follows the player into the right lane and up into a jump") {
        game.update(kDt, Input{.play = {.right = true, .jump = true}});
        advance(game, 10);
        REQUIRE(game.player().x() > 0.1F);
        REQUIRE(game.player().y() > game.track().floorAt(game.player().z()) + 0.1F);
        REQUIRE(game.player().state() == PlayerState::Airborne);
        g.modelMatrices.clear();
        g.drawVaos.clear();
        renderer.beginFrame(1280, 720, game.camera());
        game.render(renderer);
        (void)renderer.endFrame();
        const math::Vec3 feet = game.player().position();
        const std::vector<Draw> parts = drawsAtFeet(feet);
        // In the lane and up in the air, not on the floor at x = 0.
        CHECK(parts.size() == CharacterRig::kPartCount);
        CHECK(findPelvis(parts, feet) != nullptr);
    }
    SECTION("a lane change leans the runner into it, and the lean is gone once it arrives") {
        // M4.15c, the game's side of it: the sideways speed reaches the rig with the right
        // sign. The head's pivot is the highest of the fifteen; its x against the pelvis' is
        // the lean. The runner's nine meshes are told from a coin in the lane by their VAOs,
        // taken from the first frame, where nothing else is near.
        std::set<GLuint> runnerVaos;
        const auto headAgainstHips = [&] {
            g.modelMatrices.clear();
            g.drawVaos.clear();
            renderer.beginFrame(1280, 720, game.camera());
            game.render(renderer);
            (void)renderer.endFrame();
            const math::Vec3 feet = game.player().position();
            std::vector<Draw> parts = drawsAtFeet(feet);
            if (runnerVaos.empty()) {
                REQUIRE(parts.size() == CharacterRig::kPartCount);
                for (const Draw& d : parts) {
                    runnerVaos.insert(d.vao);
                }
            }
            std::erase_if(parts, [&](const Draw& d) { return !runnerVaos.contains(d.vao); });
            REQUIRE(parts.size() == CharacterRig::kPartCount);
            const Draw* pelvis = findPelvis(parts, feet);
            REQUIRE(pelvis != nullptr);
            math::Vec3 top(0.0F, -1.0e9F, 0.0F);
            for (const Draw& d : parts) {
                const math::Vec3 t = translationOf(d.matrix);
                if (t.y > top.y) {
                    top = t;
                }
            }
            return top.x - translationOf(pelvis->matrix).x;
        };
        // Running straight the neck sways a centimetre or two with the chest's twist. The full
        // lean carries it twelve.
        const float sway = 0.025F;
        CHECK(std::fabs(headAgainstHips()) < sway);
        game.update(kDt, Input{.play = {.right = true}});
        advance(game, 5);
        REQUIRE(game.player().x() > 0.5F);
        CHECK(headAgainstHips() > 2.0F * sway); // toward +x, the way it is going
        advance(game, 45);                      // three quarters of a second: arrived, settled
        CHECK(std::fabs(headAgainstHips()) < sway);
        game.update(kDt, Input{.play = {.left = true}});
        advance(game, 5);
        CHECK(headAgainstHips() < -2.0F * sway);
    }
    SECTION("the runner tucks its legs at the top of a jump and stands on them again after") {
        // The lowest pivot of the fifteen is an ankle: kAnkleHeight over the feet point while
        // that foot is planted, and well over it in the tuck.
        const auto lowestOverFeet = [&] {
            g.modelMatrices.clear();
            g.drawVaos.clear();
            renderer.beginFrame(1280, 720, game.camera());
            game.render(renderer);
            (void)renderer.endFrame();
            const math::Vec3 feet = game.player().position();
            const std::vector<Draw> parts = drawsAtFeet(feet);
            REQUIRE(parts.size() >= CharacterRig::kPartCount);
            float lowest = 1.0e9F;
            for (const Draw& d : parts) {
                lowest = std::min(lowest, translationOf(d.matrix).y - feet.y);
            }
            return lowest;
        };
        game.update(kDt, Input{.play = {.jump = true}});
        // Every loop of this flight is bounded: a broken integrator must fail, not hang.
        int frames = 0;
        while (game.player().verticalSpeed() > 0.0F) { // to the apex
            advance(game, 1);
            REQUIRE(++frames < 600);
        }
        REQUIRE(game.player().state() == PlayerState::Airborne);
        CHECK(lowestOverFeet() > CharacterRig::kAnkleHeight + 0.08F);
        // Coming down, the legs reach forward for the ground: an ankle is ahead of the hips.
        // Pushing off they trail behind them, so this tells the two ends of the jump apart.
        const float takeoff = game.player().tuning().takeoffSpeed();
        while (game.player().verticalSpeed() > -0.8F * takeoff) {
            advance(game, 1);
            REQUIRE(++frames < 600);
        }
        REQUIRE(game.player().state() == PlayerState::Airborne);
        {
            g.modelMatrices.clear();
            g.drawVaos.clear();
            renderer.beginFrame(1280, 720, game.camera());
            game.render(renderer);
            (void)renderer.endFrame();
            const math::Vec3 feet = game.player().position();
            float ahead = 0.0F; // of the feet point, which is under the hips; -z is ahead
            for (const Draw& d : drawsAtFeet(feet)) {
                const math::Vec3 t = translationOf(d.matrix);
                if (t.y - feet.y < 0.2F) { // an ankle
                    ahead = std::max(ahead, feet.z - t.z);
                }
            }
            CHECK(ahead > 0.05F);
        }
        while (game.player().state() == PlayerState::Airborne) {
            advance(game, 1);
            REQUIRE(++frames < 600);
        }
        // Back in the run a foot is planted for a few frames of every step: over a third of a
        // second the lowest ankle seen is a planted one.
        advance(game, 15);
        float planted = 1.0e9F;
        for (int i = 0; i < 20; ++i) {
            advance(game, 1);
            planted = std::min(planted, lowestOverFeet());
        }
        CHECK(planted < CharacterRig::kAnkleHeight + 0.01F);
        CHECK(planted > CharacterRig::kAnkleHeight - 0.01F);
    }
    SECTION("eighteen draws are the kitten: left of the player, a step behind, on the floor") {
        const math::Vec3 feet = game.player().position();
        const math::Vec3 catFeet(feet.x + CompanionRig::kOffsetX, feet.y,
                                 feet.z + CompanionRig::kOffsetZ);
        const std::vector<Draw> cat = catDraws(catFeet);
        REQUIRE(cat.size() == CompanionRig::kPartCount);
        const Draw* hips = findCatHips(cat, catFeet);
        REQUIRE(hips != nullptr);
        // Ten frames in it gallops: the hip joints ride lower than they stand, which is just
        // over a centimetre under the height of straight legs.
        CHECK(translationOf(hips->matrix).y < catFeet.y + CompanionRig::kRootHeight - 0.018F);
        // Facing -z like the runner: the model's +x is mirrored, and its +z points down the
        // track, tipped by the spine's pitch.
        CHECK_THAT(hips->matrix.at(0, 0), Catch::Matchers::WithinAbs(-1.0, 1e-5));
        CHECK(hips->matrix.at(2, 2) < -0.9F);
        // Twelve meshes for eighteen parts: the six leg meshes twice each, left and right.
        std::map<GLuint, int> uses;
        for (const Draw& d : cat) {
            ++uses[d.vao];
        }
        CHECK(uses.size() == 12);
        CHECK(uses[hips->vao] == 1);
        CHECK(std::ranges::count_if(uses, [](const auto& use) { return use.second == 1; }) == 6);
        CHECK(std::ranges::count_if(uses, [](const auto& use) { return use.second == 2; }) == 6);
        // The head is ahead of the hips and the tail behind them: the highest pivots at each end.
        float ahead = 0.0F;
        float behind = 0.0F;
        for (const Draw& d : cat) {
            const math::Vec3 t = translationOf(d.matrix);
            ahead = std::max(ahead, catFeet.z - t.z);
            behind = std::max(behind, t.z - catFeet.z);
        }
        CHECK(ahead > 0.15F);
        CHECK(behind > 0.05F);
        // Nothing of the kitten stands in the character's footprint.
        CHECK(drawsAtFeet(feet).size() == CharacterRig::kPartCount);
    }
    SECTION("the cat arrives in the new lane after the player, and snaps there on a restart") {
        for (int i = 0; i < 6; ++i) { // 0.1 s of moving right
            game.update(kDt, Input{.play = {.right = true}});
        }
        const float playerX = game.player().x();
        REQUIRE(playerX > 0.5F);
        g.modelMatrices.clear();
        g.drawVaos.clear();
        renderer.beginFrame(1280, 720, game.camera());
        game.render(renderer);
        (void)renderer.endFrame();
        const math::Vec3 feet = game.player().position();
        // The hips are the only draw at the kitten's own z, at the height of its hip joints,
        // within 1.5 m to the player's left: it is turned into the lane change, which swings
        // every other pivot off that line...
        const float lowest =
            CompanionRig::kRootHeight + CompanionRig::kRideHeight - CompanionRig::kBob;
        int bodies = 0;
        float catX = 0.0F;
        for (const math::Mat4& m : g.modelMatrices) {
            const math::Vec3 t = translationOf(m);
            if (std::fabs(t.z - (feet.z + CompanionRig::kOffsetZ)) < 1e-4F && t.x < feet.x &&
                t.x > feet.x - 1.5F && t.y >= feet.y + lowest - 1e-4F &&
                t.y <= feet.y + CompanionRig::kRootHeight + 1e-4F) {
                ++bodies;
                catX = t.x;
            }
        }
        REQUIRE(bodies == 1);
        // ...and it trails the lane change: still left of where it will settle.
        CHECK(catX < playerX + CompanionRig::kOffsetX - 0.05F);
        CHECK(catX > CompanionRig::kOffsetX); // but it has started moving

        game.endRun();
        game.update(kDt,
                    Input{.menu = {.confirm = true}}); // startRun: the player is back in lane 0...
        g.modelMatrices.clear();
        g.drawVaos.clear();
        renderer.beginFrame(1280, 720, game.camera());
        game.render(renderer);
        (void)renderer.endFrame();
        const math::Vec3 newFeet = game.player().position();
        const math::Vec3 newCat(newFeet.x + CompanionRig::kOffsetX, newFeet.y,
                                newFeet.z + CompanionRig::kOffsetZ);
        // ...and so is the kitten, standing square: all eighteen parts around its spot.
        const std::vector<Draw> cat = catDraws(newCat);
        CHECK(cat.size() == CompanionRig::kPartCount);
        CHECK(findCatHips(cat, newCat) != nullptr);
    }
    SECTION("the kitten sits down behind a screen and is on its feet for the next run") {
        // M4.16d, the game's side of it: game over and the menu tell the rig to sit. Seated, the
        // hip joints are 9 cm over the floor; standing, about 21.
        const auto hipsOverFloor = [&] {
            g.modelMatrices.clear();
            g.drawVaos.clear();
            renderer.beginFrame(1280, 720, game.camera());
            game.render(renderer);
            (void)renderer.endFrame();
            const math::Vec3 feet = game.player().position();
            const float catX = feet.x + CompanionRig::kOffsetX;
            const float catZ = feet.z + CompanionRig::kOffsetZ;
            float height = -1.0F;
            int found = 0;
            for (const math::Mat4& m : g.modelMatrices) {
                const math::Vec3 t = translationOf(m);
                // The hips and the tail's root are the only pivots on the kitten's own line;
                // the hips are the lower of the two.
                if (std::fabs(t.x - catX) < 1e-3F && std::fabs(t.z - catZ) < 1e-3F &&
                    t.y > feet.y + 0.02F && t.y < feet.y + 0.3F) {
                    height = found == 0 ? t.y - feet.y : std::min(height, t.y - feet.y);
                    ++found;
                }
            }
            REQUIRE(found >= 1);
            return height;
        };
        game.endRun();
        REQUIRE(game.state() == GameState::GameOver);
        for (int i = 0; i < 45; ++i) { // three quarters of a second on the game-over screen
            game.update(kDt, Input{});
        }
        CHECK_THAT(hipsOverFloor(), Catch::Matchers::WithinAbs(0.09, 0.01));

        game.update(kDt, Input{.menu = {.confirm = true}}); // a retry: a fresh run
        REQUIRE(game.state() == GameState::Running);
        CHECK(hipsOverFloor() > 0.19F); // the new run's kitten starts on its feet
        advance(game, 30);
        CHECK(hipsOverFloor() > 0.16F); // up and running
    }
    SECTION("the legs stride while running and hang straight after a restart") {
        // Ten frames at 8 m/s are well into the stride: the two thighs are turned, each its
        // own way. A restart stands the runner up again.
        const auto legs = [&]() {
            g.modelMatrices.clear();
            g.drawVaos.clear();
            renderer.beginFrame(1280, 720, game.camera());
            game.render(renderer);
            (void)renderer.endFrame();
            const math::Vec3 feet = game.player().position();
            const std::vector<Draw> parts = drawsAtFeet(feet);
            const Draw* pelvis = findPelvis(parts, feet);
            REQUIRE(pelvis != nullptr);
            const math::Vec3 hips = translationOf(pelvis->matrix);
            const Draw* legL = findPart(parts, hips + math::Vec3(0.1F, 0.0F, 0.0F));
            const Draw* legR = findPart(parts, hips + math::Vec3(-0.1F, 0.0F, 0.0F));
            REQUIRE(legL != nullptr);
            REQUIRE(legR != nullptr);
            return std::tuple{legL->matrix, legR->matrix, hips.y - feet.y};
        };
        // Row 2 of the y column: how far the thigh's own up axis tips along the track.
        const auto [leftRun, rightRun, hipsRun] = legs();
        CHECK(std::fabs(leftRun.at(2, 1)) > 0.01F);
        CHECK(std::fabs(rightRun.at(2, 1)) > 0.01F);
        CHECK(std::fabs(leftRun.at(2, 1) - rightRun.at(2, 1)) > 0.05F); // not side by side
        CHECK(hipsRun < CharacterRig::kRootHeight);                     // riding low

        game.endRun();
        game.update(kDt, Input{.menu = {.confirm = true}}); // startRun resets the rig
        const auto [leftNew, rightNew, hipsNew] = legs();
        CHECK(std::fabs(leftNew.at(2, 1)) < 1e-6F); // standing: vertical
        CHECK(std::fabs(rightNew.at(2, 1)) < 1e-6F);
        CHECK_THAT(hipsNew, Catch::Matchers::WithinAbs(
                                static_cast<double>(CharacterRig::kRootHeight), 1e-5));
    }
    SECTION("a crash seats the runner behind where it hit, breathing, until the next run") {
        // M4.15e, the game's side of it: on the game-over screen the rig is told it crashed and
        // is stepped on. The runner's fifteen draws are told from everything else by their
        // VAOs, taken from this frame, where nothing else stands in the box at its feet; the
        // pelvis and the head are the hips' pivot and the highest one.
        std::set<GLuint> runnerVaos;
        GLuint pelvisVao = 0;
        GLuint headVao = 0;
        {
            const math::Vec3 feet = game.player().position();
            const std::vector<Draw> parts = drawsAtFeet(feet);
            REQUIRE(parts.size() == CharacterRig::kPartCount);
            const Draw* pelvis = findPelvis(parts, feet);
            REQUIRE(pelvis != nullptr);
            pelvisVao = pelvis->vao;
            float top = -1.0e9F;
            for (const Draw& d : parts) {
                runnerVaos.insert(d.vao);
                if (translationOf(d.matrix).y > top) {
                    top = translationOf(d.matrix).y;
                    headVao = d.vao;
                }
            }
        }
        struct Seen {
            math::Vec3 hips;
            math::Mat4 head;
            float lowest{1.0e9F}; // the lowest pivot over the floor: an ankle or a wrist
            std::size_t parts{0};
        };
        const auto look = [&] {
            g.modelMatrices.clear();
            g.drawVaos.clear();
            renderer.beginFrame(1280, 720, game.camera());
            game.render(renderer);
            (void)renderer.endFrame();
            const math::Vec3 feet = game.player().position();
            Seen seen;
            for (std::size_t i = 0; i < g.modelMatrices.size() && i < g.drawVaos.size(); ++i) {
                if (!runnerVaos.contains(g.drawVaos[i])) {
                    continue;
                }
                ++seen.parts;
                const math::Vec3 t = translationOf(g.modelMatrices[i]);
                seen.lowest = std::min(seen.lowest, t.y - feet.y);
                if (g.drawVaos[i] == pelvisVao) {
                    seen.hips = t - feet;
                } else if (g.drawVaos[i] == headVao) {
                    seen.head = g.modelMatrices[i];
                }
            }
            REQUIRE(seen.parts == CharacterRig::kPartCount);
            return seen;
        };
        const Seen running = look();
        CHECK_THAT(running.hips.z, Catch::Matchers::WithinAbs(0.0, 1e-5)); // over its feet

        game.endRun();
        REQUIRE(game.state() == GameState::GameOver);
        const math::Vec3 where = game.player().position();
        const float time = game.runTime();
        advance(game, 6); // a tenth of a second: hit, and going back
        const Seen hit = look();
        CHECK(hit.hips.z > 0.02F);
        CHECK(hit.hips.y > 0.5F); // still up
        advance(game, 84);        // a second and a half in all: down
        const Seen seated = look();
        CHECK_THAT(seated.hips.z,
                   Catch::Matchers::WithinAbs(static_cast<double>(CharacterRig::kFallShift), 1e-4));
        CHECK(seated.hips.y < 0.25F);
        CHECK(seated.hips.y > CharacterRig::kSeatDepth - 1e-4F);
        CHECK(seated.lowest > 0.05F); // nothing through the floor: the lowest pivot is an ankle
        CHECK_THAT(seated.hips.x, Catch::Matchers::WithinAbs(0.0, 1e-5));
        // The run itself has stopped where it was: the fall is the rig's, not the player's.
        CHECK(game.player().position() == where);
        CHECK(game.runTime() == time);

        // And it goes on: ten seconds later the hips have not moved and the head has, and a
        // quarter of a second after that it has moved again.
        advance(game, 600);
        const Seen later = look();
        CHECK(later.hips == seated.hips);
        CHECK(!(later.head == seated.head));
        advance(game, 15);
        const Seen breath = look();
        CHECK(breath.hips == seated.hips);
        CHECK(!(breath.head == later.head));
        CHECK(std::fabs(translationOf(breath.head).y - translationOf(later.head).y) < 0.05F);

        // The next run stands up at once.
        game.update(kDt, Input{.menu = {.confirm = true}});
        REQUIRE(game.state() == GameState::Running);
        const Seen again = look();
        CHECK_THAT(again.hips.z, Catch::Matchers::WithinAbs(0.0, 1e-6));
        CHECK_THAT(again.hips.y, Catch::Matchers::WithinAbs(
                                     static_cast<double>(CharacterRig::kRootHeight), 1e-5));
    }
    SECTION("a crash in the air comes down before it sits") {
        // The pelvis among the draws, by its VAO, from the frame above: the hips' pivot.
        const math::Vec3 start = game.player().position();
        const std::vector<Draw> standing = drawsAtFeet(start);
        const Draw* pelvis = findPelvis(standing, start);
        REQUIRE(pelvis != nullptr);
        const GLuint pelvisVao = pelvis->vao;

        game.update(kDt, Input{.play = {.jump = true}});
        int rising = 0;
        while (game.player().verticalSpeed() > 0.3F * game.player().tuning().takeoffSpeed()) {
            advance(game, 1);        // well off the ground and still rising
            REQUIRE(++rising < 600); // never slows: fail, do not hang
        }
        REQUIRE(game.player().state() == PlayerState::Airborne);
        const math::Vec3 where = game.player().position();
        const float floor = game.track().floorAt(where.z);
        REQUIRE(where.y > floor + 0.5F);
        game.endRun();

        float highest = where.y;
        int frames = 0;
        while (game.player().state() == PlayerState::Airborne && frames < 600) {
            advance(game, 1);
            ++frames;
            highest = std::max(highest, game.player().y());
        }
        // Down within the time a jump takes, never higher than where it was hit, and nowhere
        // but straight down.
        CHECK(frames < 40);
        CHECK(frames > 5);
        CHECK(highest == where.y);
        CHECK(game.player().y() == floor);
        CHECK(game.player().x() == where.x);
        CHECK(game.player().z() == where.z);

        // The rig is told the runner is in the air, so the fall's clock waits at the recoil
        // until the touchdown: the flight is longer than kRecoilTime, and without the wait the
        // runner would be seated the moment it lands. The seat comes kSeatTime - kRecoilTime
        // after the touchdown: 8 frames on the hips are still coming down, 6 more and they rest.
        REQUIRE(static_cast<float>(frames) * kDt > CharacterRig::kRecoilTime);
        const auto hipsOverFloor = [&] {
            g.modelMatrices.clear();
            g.drawVaos.clear();
            renderer.beginFrame(1280, 720, game.camera());
            game.render(renderer);
            (void)renderer.endFrame();
            float up = -1.0F;
            for (std::size_t i = 0; i < g.modelMatrices.size() && i < g.drawVaos.size(); ++i) {
                if (g.drawVaos[i] == pelvisVao) {
                    up = translationOf(g.modelMatrices[i]).y - floor;
                }
            }
            REQUIRE(up > 0.0F); // the pelvis was drawn
            return up;
        };
        advance(game, 8);
        const float comingDown = hipsOverFloor();
        advance(game, 6);
        const float resting = hipsOverFloor();
        CHECK(comingDown > 0.28F);
        CHECK(comingDown > resting + 0.05F);
        CHECK(resting < 0.25F);

        // The blend follows it down: half way through a step the feet are between the two.
        game.endRun(); // idempotent: still one game over
        REQUIRE(game.state() == GameState::GameOver);
        advance(game, 90);
        g.modelMatrices.clear();
        g.drawVaos.clear();
        renderer.beginFrame(1280, 720, game.camera());
        game.render(renderer);
        (void)renderer.endFrame();
        // Seated on the floor: the lowest pivot near the runner is an ankle on it, and no
        // pivot of the fifteen is left up where the jump was.
        float lowest = 1.0e9F;
        std::size_t nearby = 0;
        for (const math::Mat4& m : g.modelMatrices) {
            const math::Vec3 t = translationOf(m);
            if (std::fabs(t.x - where.x) < 0.4F && t.z > where.z - 0.3F && t.z < where.z + 1.2F &&
                t.y > floor + 0.05F && t.y < floor + 1.0F) {
                lowest = std::min(lowest, t.y - floor);
                ++nearby;
            }
        }
        CHECK(nearby >= CharacterRig::kPartCount);
        CHECK_THAT(lowest, Catch::Matchers::WithinAbs(
                               static_cast<double>(CharacterRig::kAnkleHeight), 2e-3));
    }
    SECTION("the same again on the game-over screen") {
        game.endRun();
        renderer.beginFrame(1280, 720, game.camera());
        game.render(renderer);
        CHECK(renderer.endFrame().submitted == stats.submitted);
    }
}

TEST_CASE("Game::camera is the runner camera from PLAN.md", "[game][assets]") {
    fakegl::install();
    Game game = makeGame();
    advance(game, 1); // the camera is placed in update

    // (0, floor + 2.5, z + kCameraBack) looking at (0, floor + 1.1, z - 8): behind and above, down
    // the track, and it does not sway with the player's x. 4.5 m back keeps the feet, the cat at
    // z + 0.3 and the outer lanes inside a 50-degree frame (M3.4). The camera rides the floor
    // under the player, which is 0 for the first 24 m: the generator's first three picks are flat.
    const auto expectCamera = [&](float z) {
        const engine::Camera& cam = game.camera();
        const auto floor = static_cast<double>(game.track().floorAt(z));
        CHECK_THAT(cam.position.x, Catch::Matchers::WithinAbs(0.0, 1e-5));
        CHECK_THAT(cam.position.y, Catch::Matchers::WithinAbs(floor + 2.5, 1e-5));
        CHECK_THAT(cam.position.z,
                   Catch::Matchers::WithinAbs(static_cast<double>(z + Game::kCameraBack), 1e-4));
        CHECK_THAT(cam.target.x, Catch::Matchers::WithinAbs(0.0, 1e-5));
        CHECK_THAT(cam.target.y, Catch::Matchers::WithinAbs(floor + 1.1, 1e-5));
        CHECK_THAT(cam.target.z, Catch::Matchers::WithinAbs(static_cast<double>(z) - 8.0, 1e-4));
        CHECK(cam.up == math::Vec3(0.0F, 1.0F, 0.0F));
        // The player stands in front of the camera (view-space -Z).
        const math::Vec3 playerInView = math::transformPoint(cam.view(), game.player().position());
        CHECK(playerInView.z < 0.0F);
    };

    SECTION("at the start of a run") {
        CHECK(game.track().floorAt(game.player().position().z) == 0.0F);
        expectCamera(game.player().position().z);
    }
    SECTION("stays centred while the player is in the right lane") {
        game.update(kDt, Input{.play = {.right = true}});
        advance(game, 120);
        REQUIRE(game.player().lane() == 1);
        expectCamera(game.player().position().z);
    }
    SECTION("freezes on game over") {
        game.endRun();
        const engine::Camera frozen = game.camera();
        advance(game, 30, Input{.play = {.left = true, .jump = true}});
        CHECK(game.camera().position == frozen.position);
        CHECK(game.camera().target == frozen.target);
    }
}

// ------------------------------------------------------------------ M2.3: the track
TEST_CASE("Game runs the player down the track at the curve's speed and keeps the floor under it",
          "[game][assets]") {
    fakegl::install();
    Game game = makeGame();
    const game::DifficultyTuning curve{};
    STATIC_CHECK(game::DifficultyTuning{}.baseSpeed > 0.0F);

    advance(game, 120); // two seconds at 60 Hz: at least 2 * base, a little more as speed rises
    CHECK(game.player().z() <= -2.0F * curve.baseSpeed);
    CHECK(game.player().z() > -2.0F * curve.maxSpeed);
    CHECK(game.track().chunkAt(game.player().z()) != nullptr);
    CHECK(game.track().chunkAt(game.player().z() + Game::kCameraBack) != nullptr); // the camera too
    // The camera moved with the player.
    CHECK_THAT(game.camera().position.z,
               Catch::Matchers::WithinAbs(
                   static_cast<double>(game.player().z() + Game::kCameraBack), 1e-4));

    SECTION("game over stops the run; restart starts over on a fresh track") {
        game.endRun();
        const float frozenZ = game.player().z();
        advance(game, 60);
        CHECK(game.player().z() == frozenZ);

        game.update(kDt, Input{.menu = {.confirm = true}});
        CHECK(game.player().z() <= 0.0F);
        CHECK(game.player().z() > -1.0F);
        CHECK(backZ(game.track()) == 0.0F);
        CHECK(game.track().chunkAt(0.0F) != nullptr);
    }
}

TEST_CASE("A steady-state frame allocates nothing", "[game][assets]") {
    fakegl::install();
    Renderer renderer = makeRenderer();
    Game game = makeGame();

    const auto frame = [&] {
        g.modelMatrices.clear();
        g.drawVaos.clear(); // the fixture's own recording must not grow either
        g.brightnessZoneCounts.clear();
        g.pointLightCounts.clear();
        g.floats.clear();
        game.update(kDt, Input{});
        renderer.beginFrame(1280, 720, game.camera());
        game.render(renderer);
        (void)renderer.endFrame();
    };

    // Warm up: first-frame growth of the draw list and the uniform-location cache is allowed.
    // The fixture's own per-draw recording is sized up front: kit chunks differ in how many
    // meshes they draw, so a later frame may record more than the first one did.
    g.modelMatrices.reserve(fakegl::kRecordingCapacity);
    g.drawVaos.reserve(fakegl::kRecordingCapacity);
    g.brightnessZoneCounts.reserve(fakegl::kRecordingCapacity);
    g.pointLightCounts.reserve(fakegl::kRecordingCapacity);
    g.floats.reserve(fakegl::kRecordingCapacity);
    frame();
    frame();
    // M4.17c: the interface program looks up its per-quad uniform names when the first quad is
    // drawn, and the cache keeps them. In the game that is the menu, on the very first frame.
    // This fixture starts inside a run, which may end on an obstacle in the frames below and
    // show the game over screen: one quad here stands in for the menu.
    renderer.beginFrame(1280, 720, game.camera());
    renderer.submitUi(engine::UiQuad{});
    (void)renderer.endFrame();

    // 600 frames = 10 s: about 80 m of track, several chunk recycles, lane changes and jumps.
    const std::size_t before = g_allocations;
    for (int i = 0; i < 600; ++i) {
        const Input input{.play = {.left = i % 97 == 0, .right = i % 61 == 0, .jump = i % 45 == 0}};
        g.modelMatrices.clear();
        g.drawVaos.clear();
        g.brightnessZoneCounts.clear();
        g.pointLightCounts.clear();
        g.floats.clear();
        game.update(kDt, input);
        renderer.beginFrame(1280, 720, game.camera());
        game.render(renderer);
        (void)renderer.endFrame();
    }
    const std::size_t allocations = g_allocations - before;
    CHECK(allocations == 0);
}

// ------------------------------------------------------------------ M2.5: generator in the game
TEST_CASE("Game fills the track from the kit pool and reseeds on restart", "[game][assets]") {
    fakegl::install();

    SECTION("every slot carries a chunk tagged kit") {
        const Game game = makeGame();
        for (const game::PlacedChunk& c : game.track().chunks()) {
            REQUIRE(c.prefab != nullptr);
            CHECK(c.prefab->hasTag("kit"));
        }
        // The start phase: the slot behind the start line, the one under the player and the one
        // ahead are flat chunks tagged start (M4.10), so every run begins on floor 0 under open
        // sky and stays there for 24 m. The kit has one such chunk, so every run opens the same.
        std::set<std::string> firstNames;
        for (std::uint32_t seed = 1; seed <= 12; ++seed) {
            const Game other = makeGame(seed);
            INFO("seed " << seed);
            for (const float z : {6.0F, -1.0F, -13.0F}) {
                const game::PlacedChunk* slot = other.track().chunkAt(z);
                REQUIRE(slot != nullptr);
                REQUIRE(slot->prefab != nullptr);
                CHECK(slot->prefab->exitY == 0.0F);
                CHECK(slot->prefab->hasTag(game::kStartTag));
                CHECK(slot->baseY == 0.0F);
            }
            CHECK(other.player().y() == 0.0F);
            CHECK(other.track().floorAt(-23.9F) == 0.0F);
            const game::PlacedChunk* first = other.track().chunkAt(-1.0F);
            REQUIRE(first != nullptr);
            REQUIRE(first->prefab != nullptr);
            firstNames.insert(first->prefab->name);
        }
        CHECK(firstNames == std::set<std::string>{"entrance"});
    }
    SECTION("the same seed gives the same track, a different seed a different one") {
        const auto names = [](const Game& which) {
            std::vector<std::string> out;
            for (const game::PlacedChunk& c : which.track().chunks()) {
                out.push_back(c.prefab->name);
            }
            return out;
        };
        Game a = makeGame(1234);
        Game b = makeGame(1234);
        Game c = makeGame(4321);
        CHECK(a.seed() == 1234);
        CHECK(names(a) == names(b));
        // Run both 300 m: the recycled chunks must agree too.
        for (int i = 0; i < 2400; ++i) {
            a.update(kDt, Input{});
            b.update(kDt, Input{});
        }
        CHECK(names(a) == names(b));
        for (const game::PlacedChunk& ch : a.track().chunks()) {
            CHECK(ch.prefab != nullptr); // recycled slots got data from the generator
        }
        // 4321 differs somewhere in the first 300 m (nine kit chunks, 30+ picks).
        for (int i = 0; i < 2400; ++i) {
            c.update(kDt, Input{});
        }
        CHECK(names(a) != names(c));
    }
    SECTION("restart draws a new seed and rebuilds the track with data") {
        Game game = makeGame();
        const std::uint32_t first = game.seed();
        advance(game, 600);
        game.endRun();
        game.update(kDt, Input{.menu = {.confirm = true}});
        // Run k of a session uses seed + k: a pure function of the first seed, independent of
        // how far the previous run got, so a whole session replays from one number.
        CHECK(game.seed() == first + 1);
        CHECK(backZ(game.track()) == 0.0F);
        for (const game::PlacedChunk& ch : game.track().chunks()) {
            CHECK(ch.prefab != nullptr);
        }
        // Deterministic: a second game from the same first seed restarts to the same second seed
        // even though it never ran, and lays out the same track.
        Game twin = makeGame(first);
        twin.endRun();
        twin.update(kDt, Input{.menu = {.confirm = true}});
        CHECK(twin.seed() == game.seed());
        for (std::size_t i = 0; i < game.track().chunks().size(); ++i) {
            const game::ChunkPrefab* mine = game.track().chunks()[i].prefab;
            const game::ChunkPrefab* theirs = twin.track().chunks()[i].prefab;
            REQUIRE(mine != nullptr);
            REQUIRE(theirs != nullptr);
            CHECK(theirs->name == mine->name);
        }
    }
}

// ------------------------------------------------------------------ M2.6: collision in the game
namespace {

// The first seed in [1, 200) whose fourth slot (world z in [-36, -24), the first pick after the
// flat start) is `name`, so a scenario against that chunk's layout is deterministic and its
// floor heights are the chunk's own.
std::optional<std::uint32_t> seedWithFourthSlot(std::string_view name) {
    for (std::uint32_t seed = 1; seed < 200; ++seed) {
        const Game probe = makeGame(seed);
        std::vector<const game::PlacedChunk*> slots;
        for (const game::PlacedChunk& c : probe.track().chunks()) {
            slots.push_back(&c);
        }
        std::ranges::sort(slots, [](const game::PlacedChunk* a, const game::PlacedChunk* b) {
            return a->zStart > b->zStart;
        });
        if (slots[3]->prefab != nullptr && slots[3]->prefab->name == name) {
            return seed;
        }
    }
    return std::nullopt;
}

// The live obstacle nearest the start line in `lane`, or null.
const Obstacle* firstObstacleInLane(const Game& game, int lane) {
    const Obstacle* best = nullptr;
    for (const Obstacle& o : game.obstacles().items()) {
        if (!o.live || o.lane != lane) {
            continue;
        }
        if (best == nullptr || o.position.z > best->position.z) {
            best = &o;
        }
    }
    return best;
}

// Runs passively at `dt` until the run ends or `maxFrames` pass; the frames used.
int runUntilOver(Game& game, int maxFrames, float dt = kDt) {
    int frames = 0;
    while (game.state() == GameState::Running && frames < maxFrames) {
        game.update(dt, Input{});
        ++frames;
    }
    return frames;
}

// The first seed in [1, 200) whose first lane-0 obstacle is already spawned at the start and is
// of `kind`, so a scenario can be scripted against it.
std::optional<std::uint32_t> seedWithFirstLaneZero(game::CellKind kind,
                                                   const game::GameTuning& tuning) {
    for (std::uint32_t seed = 1; seed < 200; ++seed) {
        const Game probe = makeGame(seed, tuning);
        const Obstacle* first = firstObstacleInLane(probe, 0);
        if (first != nullptr && probe.obstacles().specOf(*first).cellKind == kind) {
            return seed;
        }
    }
    return std::nullopt;
}

} // namespace

TEST_CASE("Running straight ends the run on the first obstacle in the lane", "[game][assets]") {
    fakegl::install();
    // Nothing spawns inside the opening; past it, patterns come at the curve's density and two
    // thirds of the single pieces land in lane 0, so a passive run ends well within a minute.
    for (const std::uint32_t seed : {1U, 7U, 1234U, 99999U}) {
        Game game = makeGame(seed);
        INFO("seed " << seed);
        for (const Obstacle& o : game.obstacles().items()) {
            if (o.live) {
                CHECK(o.position.z <= -game::SpawnTuning{}.openingMeters);
            }
        }
        (void)runUntilOver(game, 60 * 60);
        REQUIRE(game.state() == GameState::GameOver);
        CHECK(game.player().z() < -game::SpawnTuning{}.openingMeters);
        // What it hit is a live obstacle covering lane 0, and nothing covering lane 0 stands
        // before it: the run ended on the first one.
        const Obstacle* hit = game.obstacles().hit(game.player().box());
        REQUIRE(hit != nullptr);
        CHECK(hit == firstObstacleInLane(game, 0));
        CHECK(hit->position.z < game.player().z() + 1.0F);
        // The run time and position freeze on game over.
        const float z = game.player().z();
        const float t = game.runTime();
        advance(game, 60);
        CHECK(game.player().z() == z);
        CHECK(game.runTime() == t);
    }
}

TEST_CASE("The first obstacle in the lane: jump a hop or a hurdle, sidestep a Dodge kind",
          "[game][assets]") {
    fakegl::install();
    const game::PlayerTuning tuning{};
    const game::GameTuning shipped = shippedTuning();

    SECTION("a jump timed so that the piece passes under the apex clears it") {
        // M3.12: a run opens on hops, so the shipped set has one waiting at the start. A hurdle
        // is at home 0.4 up the ramp; a set of one `.J.` pattern puts one at the start line.
        const bool hurdle = GENERATE(false, true);
        const game::CellKind kind = hurdle ? game::CellKind::Hurdle : game::CellKind::Hop;
        game::GameTuning run = shipped;
        if (hurdle) {
            game::Pattern single{.rowCount = 1, .weight = 1, .gapSeconds = 0.6F};
            REQUIRE(game::parsePatternRow(".J.", single.rows[0]));
            run.spawn.patterns = game::PatternSet{};
            run.spawn.patterns.items[0] = single;
            run.spawn.patterns.count = 1;
        }
        const std::optional<std::uint32_t> found = seedWithFirstLaneZero(kind, run);
        REQUIRE(found.has_value());
        Game game = makeGame(found.value_or(0), run);
        const Obstacle target = *firstObstacleInLane(game, 0);
        INFO("seed " << found.value_or(0) << ", " << game.obstacles().specOf(target).asset->name
                     << " at z " << target.position.z);
        CHECK(game.obstacles().specOf(target).cellKind == kind);
        CHECK(game.obstacles().specOf(target).asset->boundsMax.y <= tuning.maxJumpTop());
        CHECK((game.obstacles().specOf(target).asset->boundsMax.y <=
               game::ObstacleField::kHopMaxTop) == !hurdle);
        // Take off when the box's centre is half a jump ahead: mid-jump over the obstacle.
        const float centre = 0.5F * (target.box.min.z + target.box.max.z);
        while (game.player().z() - centre > 0.5F * game.speed() * tuning.jumpDuration) {
            game.update(kDt, Input{});
            REQUIRE(game.state() == GameState::Running);
        }
        game.update(kDt, Input{.play = {.jump = true}});
        REQUIRE(game.player().state() == PlayerState::Airborne);
        while (game.player().z() > target.box.min.z - 1.0F) {
            game.update(kDt, Input{});
            INFO("z " << game.player().z() << " y " << game.player().y());
            REQUIRE(game.state() == GameState::Running);
        }
        CHECK(game.state() == GameState::Running);
        CHECK(game.player().lane() == 0);
    }
    SECTION("a step into the open lane passes a Dodge kind, which no jump could") {
        const std::optional<std::uint32_t> found =
            seedWithFirstLaneZero(game::CellKind::Dodge, shipped);
        REQUIRE(found.has_value());
        Game game = makeGame(found.value_or(0), shipped);
        const Obstacle target = *firstObstacleInLane(game, 0);
        INFO("seed " << found.value_or(0) << ", " << game.obstacles().specOf(target).asset->name
                     << " at z " << target.position.z);
        CHECK(game.obstacles().specOf(target).asset->boundsMax.y > tuning.maxJumpTop());
        // The pattern leaves its anchor lane open: a lane that is Free at the piece's cell and
        // the three before it (the other pieces of a pattern are at most three cells apart).
        const game::PlacedChunk* slot = game.track().chunkAt(target.position.z);
        REQUIRE(slot != nullptr);
        const game::LaneOccupancy grid = game.obstacles().occupancyOf(*slot);
        int open = 0;
        for (const int lane : {-1, 1}) {
            bool free = true;
            for (std::size_t m = target.metre > 3 ? target.metre - 3 : 0; m <= target.metre; ++m) {
                free = free && grid.at(lane, m) == game::CellKind::Free;
            }
            if (free) {
                open = lane;
            }
        }
        REQUIRE(open != 0);
        while (game.player().z() > target.box.max.z + 4.0F) {
            game.update(kDt, Input{});
            REQUIRE(game.state() == GameState::Running);
        }
        game.update(kDt, Input{.play = {.left = open < 0, .right = open > 0}});
        while (game.player().z() > target.box.min.z - 1.0F) {
            game.update(kDt, Input{});
            INFO("z " << game.player().z() << " x " << game.player().x());
            REQUIRE(game.state() == GameState::Running);
        }
        CHECK(game.player().lane() == open);
    }
}

TEST_CASE("stairs: the player climbs the ramp, the camera rides the floor, obstacles sit on top",
          "[game][assets]") {
    fakegl::install();
    const std::optional<std::uint32_t> found = seedWithFourthSlot("stairs");
    REQUIRE(found.has_value());
    const std::uint32_t seed = found.value_or(0);

    // stairs in the fourth slot: flat until z = -28, a 1 m rise over [-30, -28], then the upper
    // floor to the far edge at z = -36. Chunks carry no obstacles (M3.6) but the spawner may
    // put one past the opening at z = -30, so every section runs in ghost mode: these test the
    // floor, not collisions.
    SECTION("passive run: grounded y equals the floor every frame, up and over the top") {
        Game game = makeGame(seed);
        game.setGhost(true);
        bool onFloor = true;
        bool cameraOnFloor = true;
        bool sawSlope = false;
        int frames = 0;
        while (game.player().z() > -35.5F && frames < 600) {
            game.update(kDt, Input{});
            ++frames;
            const float floor = game.track().floorAt(game.player().z());
            onFloor = onFloor && std::fabs(game.player().y() - floor) < 1e-5F;
            cameraOnFloor =
                cameraOnFloor &&
                std::fabs(game.camera().position.y - (floor + Game::kCameraHeight)) < 1e-5F &&
                std::fabs(game.camera().target.y - (floor + Game::kLookAtHeight)) < 1e-5F;
            sawSlope = sawSlope || (floor > 0.1F && floor < 0.9F);
        }
        CHECK(onFloor);
        CHECK(cameraOnFloor);
        CHECK(sawSlope);
        CHECK(game.state() == GameState::Running);
        CHECK(game.player().y() == 1.0F); // standing on the upper floor near the far edge
    }
    SECTION("the cat stands on the floor under its own z, not the player's, on the ramp") {
        // Half way up the ramp the cat, 0.3 m behind, is 15 cm lower than the player.
        Game game = makeGame(seed);
        game.setGhost(true);
        Renderer renderer = makeRenderer();
        while (game.player().z() > -29.0F) {
            game.update(kDt, Input{});
        }
        REQUIRE(game.player().y() > 0.3F);
        REQUIRE(game.player().y() < 0.7F);
        g.modelMatrices.clear();
        g.drawVaos.clear();
        renderer.beginFrame(1280, 720, game.camera());
        game.render(renderer);
        (void)renderer.endFrame();
        const math::Vec3 feet = game.player().position();
        const float catZ = feet.z + CompanionRig::kOffsetZ;
        const float catFloor = game.track().floorAt(catZ);
        REQUIRE(catFloor < feet.y - 0.1F);
        const math::Vec3 catFeet(feet.x + CompanionRig::kOffsetX, catFloor, catZ);
        const std::vector<Draw> cat = catDraws(catFeet);
        REQUIRE(cat.size() == CompanionRig::kPartCount);
        CHECK(findCatHips(cat, catFeet) != nullptr);
    }
    SECTION("a jump before the ramp lands on the slope and the player then walks up it") {
        Game game = makeGame(seed);
        game.setGhost(true);
        while (game.player().z() > -26.0F) {
            game.update(kDt, Input{});
        }
        game.update(kDt, Input{.play = {.jump = true}});
        REQUIRE(game.player().state() == game::PlayerState::Airborne);
        while (game.player().state() == game::PlayerState::Airborne &&
               game.state() == GameState::Running) {
            game.update(kDt, Input{});
        }
        REQUIRE(game.state() == GameState::Running);
        const float landedZ = game.player().z();
        const float landedFloor = game.track().floorAt(landedZ);
        CHECK(landedZ < -28.0F); // on the ramp...
        CHECK(landedZ > -30.0F);
        CHECK(landedFloor > 0.3F); // ...part way up: not back at 0, not already on top
        CHECK(landedFloor < 1.0F);
        CHECK_THAT(game.player().y(),
                   Catch::Matchers::WithinAbs(static_cast<double>(landedFloor), 1e-5));
        while (game.player().z() > -31.0F) {
            game.update(kDt, Input{});
            const float floor = game.track().floorAt(game.player().z());
            CHECK_THAT(game.player().y(),
                       Catch::Matchers::WithinAbs(static_cast<double>(floor), 1e-5));
        }
        CHECK(game.player().y() == 1.0F);
        CHECK(game.state() == GameState::Running);
    }
}

TEST_CASE("F1 pauses the run for the orbit walk and F1 again resumes it", "[game][assets]") {
    fakegl::install();
    Renderer renderer = makeRenderer();
    Game game = makeGame(7);
    advance(game, 60);
    REQUIRE(game.state() == GameState::Running);
    CHECK_FALSE(game.inspector().active());

    const float distance = game.distance();
    const float runTime = game.runTime();
    const std::size_t live = game.obstacles().liveCount();
    const engine::Camera runner = game.camera();
    const auto frame = [&] {
        g.floats.clear();
        renderer.beginFrame(1280, 720, game.camera());
        game.render(renderer);
        return renderer.endFrame();
    };
    (void)frame();
    CHECK(g.floats.front().second == Game::kFogStart); // running: the real fog

    game.update(kDt, Input{.toggleInspect = true});
    REQUIRE(game.inspector().active());

    SECTION("nothing advances, whatever the play input") {
        advance(game, 120, Input{.play = {.left = true, .jump = true}});
        advance(game, 120, Input{.menu = {.confirm = true}, .play = {.right = true}});
        CHECK(game.state() == GameState::Running);
        CHECK(game.distance() == distance);
        CHECK(game.runTime() == runTime);
        CHECK(game.obstacles().liveCount() == live);
        CHECK(game.player().lane() == 0);
        CHECK(game.player().state() == PlayerState::Grounded);
    }
    SECTION("the camera orbits the slot under the player at kInspectDistance, fog lifted") {
        const engine::Camera orbit = game.camera();
        CHECK_FALSE(orbit.position == runner.position);
        CHECK(orbit.zFar == Game::kFarPlane);
        const game::PlacedChunk* slot = game.track().chunkAt(game.player().z());
        REQUIRE(slot != nullptr);
        CHECK(orbit.target.z == (slot->zStart + slot->zEnd()) * 0.5F);
        CHECK(orbit.target.y == slot->baseY + game::Inspector::kHeight);
        CHECK_THAT(
            static_cast<double>(math::length(orbit.position - orbit.target)),
            Catch::Matchers::WithinAbs(static_cast<double>(game::Inspector::kDistance), 1e-3));
        (void)frame();
        CHECK(g.floats.front().second == Renderer::kNoFog);
    }
    SECTION("the wireframes are on by default: the player box and one per live obstacle") {
        const FrameStats on = frame();
        CHECK(static_cast<std::size_t>(on.wireframes) == 1 + game.obstacles().liveCount());
        CHECK(game.obstacles().liveCount() > 0);
        CHECK(on.drawCalls == on.submitted + on.blendedDraws + on.wireframes + on.hudElements);
        game.update(kDt, Input{.inspect = {.toggleWireframe = true}});
        CHECK_FALSE(game.inspector().wireframes());
        CHECK(frame().wireframes == 0);
    }
    SECTION("F1 again resumes on that very frame: one step on, runner camera, fog back") {
        game.update(kDt, Input{.toggleInspect = true});
        CHECK_FALSE(game.inspector().active());
        // The toggle frame already runs: one frame of movement, no more, from where it paused.
        CHECK(game.distance() > distance);
        CHECK(game.distance() < distance + (kDt * game.speed()) + 1e-3F);
        CHECK(game.camera().position.y == runner.position.y);
        CHECK(game.camera().position.z < runner.position.z);
        CHECK(game.camera().position.z > runner.position.z - 0.3F);
        (void)frame();
        CHECK(g.floats.front().second == Game::kFogStart);
        CHECK(frame().wireframes == 0); // no overlay outside the walk
        advance(game, 10);
        CHECK(game.distance() > distance + 1.0F);
    }
    SECTION("a restart leaves the walk") {
        game.restart();
        CHECK_FALSE(game.inspector().active());
        CHECK(game.state() == GameState::Running);
    }
}

// ------------------------------------------------------------------ M2.7: game over + restart
TEST_CASE("Game over ignores everything but restart and the inspect toggle", "[game][assets]") {
    fakegl::install();
    Game game = makeGame(7);
    advance(game, 30);
    game.endRun();
    REQUIRE(game.state() == GameState::GameOver);
    const float z = game.player().z();
    const float x = game.player().x();
    const int lane = game.player().lane();
    const float t = game.runTime();
    const engine::Camera cam = game.camera();

    advance(game, 120, Input{.play = {.left = true, .jump = true}});
    advance(game, 120, Input{.play = {.right = true}});
    CHECK(game.state() == GameState::GameOver);
    CHECK(game.player().z() == z);
    CHECK(game.player().x() == x);
    CHECK(game.player().lane() == lane);
    CHECK(game.player().y() == 0.0F);
    CHECK(game.runTime() == t);
    CHECK(game.camera().position == cam.position);
    CHECK(game.camera().target == cam.target);
    CHECK_THAT(game.distance(), Catch::Matchers::WithinAbs(static_cast<double>(-z), 1e-6));

    SECTION("F1 still works on the game-over screen, and Enter steps slots there, not restarts") {
        game.update(kDt, Input{.toggleInspect = true});
        CHECK(game.inspector().active());
        CHECK(game.state() == GameState::GameOver);
        const std::size_t slot = game.inspector().slot();
        game.update(kDt, Input{.menu = {.confirm = true}, .inspect = {.nextSlot = true}});
        CHECK(game.state() == GameState::GameOver);
        CHECK(game.inspector().slot() == (slot + 1) % game::Track::kChunkCount);
        game.update(kDt, Input{.toggleInspect = true});
        game.update(kDt, Input{.menu = {.confirm = true}});
        CHECK(game.state() == GameState::Running);
    }
    SECTION("endRun twice is one game over") {
        game.endRun();
        CHECK(game.state() == GameState::GameOver);
        CHECK(game.runTime() == t);
    }
}

// M4.6b: a screen no longer tints the sky. The post pass darkens the finished picture instead
// (the post case below), so the sky a screen uploads is the run's.
TEST_CASE("The sky is the clock's in every state", "[game][assets]") {
    fakegl::install();
    Renderer renderer = makeRenderer();
    Game game = makeMenuGame(7);
    const auto frame = [&] {
        renderer.beginFrame(1280, 720, game.camera());
        game.render(renderer);
        (void)renderer.endFrame();
    };
    // The sky as skyAt gives it for the game's clock.
    const auto checkSky = [&] {
        frame();
        const engine::Sky sky = game::skyAt(game.timeOfDay()).colors;
        CHECK(g.lastSkyZenith == sky.zenith);
        CHECK(g.lastSkyHorizon == sky.horizon);
        CHECK(g.lastSkyGround == sky.ground);
    };

    SECTION("menu, run, pause, game over and the orbit walk: all three colors untouched") {
        checkSky(); // menu
        game.update(kDt, kConfirm);
        advance(game, 10);
        checkSky(); // running
        game.update(kDt, kEscape);
        REQUIRE(game.state() == GameState::Paused);
        checkSky();
        game.update(kDt, kConfirm);
        game.endRun();
        REQUIRE(game.state() == GameState::GameOver);
        checkSky();
        game.update(kDt, Input{.toggleInspect = true});
        REQUIRE(game.inspector().active());
        checkSky();
    }
    SECTION("the fog and the clear color are the horizon, whatever the state") {
        for (int state = 0; state < 3; ++state) {
            if (state == 1) {
                game.update(kDt, kConfirm);
            }
            if (state == 2) {
                game.endRun();
            }
            frame();
            CHECK(g.lastFogColor == g.lastSkyHorizon);
            frame(); // the horizon render() names is what the next beginFrame clears with
            CHECK(g.lastClearColor == g.lastSkyHorizon);
        }
    }
    SECTION("the sky is drawn once a frame, first, with the depth test off") {
        game.update(kDt, kConfirm);
        advance(game, 30);
        const int before = g.skyDraws;
        frame();
        frame();
        CHECK(g.skyDraws == before + 2);
        CHECK(g.skyDrawsWithDepthTest == 0);
        CHECK(g.skyDrawsAfterScene == 0);
        CHECK(g.depthTest); // on again when the frame ends
    }
}

TEST_CASE("Fog: set every frame, saturated before the far plane, the horizon as its color",
          "[game][assets]") {
    STATIC_CHECK(Game::kFogStart > 0.0F);
    STATIC_CHECK(Game::kFogStart < Game::kFogEnd);
    STATIC_CHECK(Game::kFogEnd < Game::kFarPlane); // nothing reaches the clip plane unfogged
    fakegl::install();
    Renderer renderer = makeRenderer();
    Game game = makeGame(7);

    const auto frame = [&] {
        g.floats.clear();
        renderer.beginFrame(1280, 720, game.camera());
        game.render(renderer);
        (void)renderer.endFrame();
    };
    frame();
    frame(); // the second frame clears with the game's horizon
    // The solids' pass carries the game's distances, the overlays kNoFog.
    CHECK(g.floats == std::vector<std::pair<GLint, float>>{{fakegl::kLocFogStart, Game::kFogStart},
                                                           {fakegl::kLocFogEnd, Game::kFogEnd},
                                                           {fakegl::kLocFogStart, Renderer::kNoFog},
                                                           {fakegl::kLocFogEnd, Renderer::kNoFog}});
    CHECK(g.lastFogColor == g.lastClearColor);
    CHECK(g.lastFogColor == game::skyAt(game.timeOfDay()).colors.horizon);
    CHECK(g.lastCameraPosition == game.camera().position);

    const math::Vec3 running = g.lastFogColor;
    game.endRun();
    frame();
    frame();
    CHECK(g.lastFogColor == g.lastSkyHorizon);
    CHECK(g.lastFogColor == running); // game over leaves the sky alone, so the fog too
}

TEST_CASE("Ten restarts leak nothing and each starts a clean run", "[game][assets]") {
    fakegl::install();
    Renderer renderer = makeRenderer();
    Game game = makeGame(100);
    const std::uint32_t first = game.seed();

    const auto frame = [&](const Input& input) {
        g.modelMatrices.clear();
        g.drawVaos.clear();
        g.brightnessZoneCounts.clear();
        g.pointLightCounts.clear();
        g.floats.clear();
        game.update(kDt, input);
        renderer.beginFrame(1280, 720, game.camera());
        game.render(renderer);
        (void)renderer.endFrame();
    };
    // Warm-up: one run into a game over and back, so every path has sized its containers; the
    // fixture's per-draw recording is sized up front since later runs may draw more meshes.
    g.modelMatrices.reserve(fakegl::kRecordingCapacity);
    g.drawVaos.reserve(fakegl::kRecordingCapacity);
    g.brightnessZoneCounts.reserve(fakegl::kRecordingCapacity);
    g.pointLightCounts.reserve(fakegl::kRecordingCapacity);
    while (game.state() == GameState::Running) {
        frame(Input{});
    }
    frame(Input{.menu = {.confirm = true}});
    REQUIRE(game.state() == GameState::Running);

    const std::size_t before = g_allocations;
    for (int run = 0; run < 10; ++run) {
        int frames = 0;
        while (game.state() == GameState::Running && frames < 60 * 60) {
            frame(Input{.play = {.left = frames % 50 == 0, .jump = frames % 37 == 0}});
            ++frames;
        }
        if (game.state() != GameState::GameOver) {
            game.endRun(); // a run that survived a minute still has to restart cleanly
        }
        frame(Input{});
        frame(Input{.menu = {.confirm = true}});
    }
    const std::size_t allocations = g_allocations - before;

    CHECK(allocations == 0);
    CHECK(game.state() == GameState::Running);
    CHECK(game.seed() == first + 11); // the warm-up restart plus ten more
    CHECK(game.runTime() <= kDt + 1e-6F);
    CHECK(game.player().z() >= -0.5F);
    CHECK(game.player().lane() == 0);
    CHECK(game.player().y() == 0.0F);
    CHECK(backZ(game.track()) == 0.0F);
    for (const game::PlacedChunk& c : game.track().chunks()) {
        REQUIRE(c.prefab != nullptr);
        CHECK(c.prefab->hasTag("kit"));
    }
}

// ------------------------------------------------------------------ M2.8: the distance meter
TEST_CASE("The HUD shows the distance in every state", "[game][assets]") {
    fakegl::install();
    Renderer renderer = makeRenderer();
    Game game = makeGame(7);

    const auto hudGlyphs = [&] {
        renderer.beginFrame(1280, 720, game.camera());
        game.render(renderer);
        return renderer.endFrame().hudElements;
    };

    // The HUD is drawn last: the distance row first ('m' first), then the score row. Distinct
    // digits use distinct meshes (VAOs), which is how "16 m" is told apart from "00 m". With the
    // score at 0 the frame ends with the distance glyphs followed by one '0'.
    const auto distinctDistanceVaos = [&](int glyphs) {
        const auto end = g.drawVaos.end() - 1; // skip the score's single '0'
        std::set<GLuint> vaos(end - glyphs, end);
        return vaos.size();
    };

    CHECK(hudGlyphs() == 3); // "0 m" and "0" before the first update
    CHECK(distinctDistanceVaos(2) == 2);
    advance(game, 60 * 2); // 2 s at 8 m/s = 16 m, still inside the obstacle-free start chunks
    REQUIRE(game.state() == GameState::Running);
    CHECK_THAT(game.distance(), Catch::Matchers::WithinAbs(16.0, 0.5));
    const std::size_t scoreDigits = Hud::digitsOf(game.score(), scratchDigits());
    g.drawVaos.clear();
    CHECK(hudGlyphs() == 3 + static_cast<int>(scoreDigits)); // "16 m" plus the score
    CHECK(g.drawVaos[g.drawVaos.size() - 1 - scoreDigits] !=
          g.drawVaos[g.drawVaos.size() - 2 - scoreDigits]); // '6' != '1'

    game.endRun();
    // M4.17c: the game over screen is a panel that shows the distance and the coins itself, so
    // the run's meter goes. No glyph mesh is drawn, and the screen's quads are: its eight
    // shapes and the letters of "16 m" among them.
    REQUIRE(static_cast<int>(game.distance()) == 16);
    CHECK(hudGlyphs() == 0);
    CHECK(renderer.lastFrameStats().uiQuads > 8 + inked(game::screens::kGameOver) + inked("16 m"));
    advance(game, 60);
    CHECK(hudGlyphs() == 0);

    game.update(kDt, Input{.menu = {.confirm = true}});
    CHECK(game.distance() < 1.0F);
    CHECK(game.score() == 0);
    CHECK(hudGlyphs() == 3); // back to "0 m" and "0"
}

// ------------------------------------------------------------------ M3.5: collectibles
namespace {
// The first seed whose ghost run scores within `frames` frames: a row in the player's lane.
std::optional<std::uint32_t> seedThatScores(int frames) {
    for (std::uint32_t seed = 1; seed < 60; ++seed) {
        Game game = makeGame(seed);
        game.setGhost(true);
        for (int i = 0; i < frames; ++i) {
            game.update(kDt, Input{});
            if (game.score() > 0) {
                return seed;
            }
        }
    }
    return std::nullopt;
}
} // namespace

TEST_CASE("Collectibles: rows are spawned, drawn, collected once and scored",
          "[game][assets][collectibles]") {
    fakegl::install();
    Renderer renderer = makeRenderer();

    SECTION("a fresh run has rows ahead and draws every live one at its own position") {
        Game game = makeGame(5);
        CHECK(game.score() == 0);
        // The nine slots were filled at startRun; the spawn is random per segment, but over
        // eight chunks ahead there is always something.
        std::size_t live = 0;
        for (const game::Collectible& c : game.collectibles().items()) {
            live += c.live ? 1 : 0;
        }
        REQUIRE(live > 0);
        g.modelMatrices.clear();
        renderer.beginFrame(1280, 720, game.camera());
        game.render(renderer);
        (void)renderer.endFrame();
        // Every live item is drawn exactly where transformOf puts it (clock 0: rest position).
        for (const game::Collectible& c : game.collectibles().items()) {
            if (!c.live) {
                continue;
            }
            const math::Vec3 at = translationOf(game.collectibles().transformOf(c));
            const bool drawn = std::ranges::any_of(g.modelMatrices, [&](const math::Mat4& m) {
                const math::Vec3 t = translationOf(m);
                return std::fabs(t.x - at.x) < 1e-5F && std::fabs(t.y - at.y) < 1e-5F &&
                       std::fabs(t.z - at.z) < 1e-5F;
            });
            CHECK(drawn);
        }
    }
    SECTION("a ghost run through a row scores once per item and pops them") {
        const std::optional<std::uint32_t> seed = seedThatScores(600);
        REQUIRE(seed.has_value());
        Game game = makeGame(seed.value_or(1));
        game.setGhost(true);
        int lastScore = 0;
        int increases = 0;
        int maxJump = 0;
        bool sawPop = false;
        for (int i = 0; i < 600; ++i) {
            game.update(kDt, Input{});
            if (game.score() > lastScore) {
                ++increases;
                maxJump = std::max(maxJump, game.score() - lastScore);
                lastScore = game.score();
            }
            sawPop = sawPop || game.collectibles().popCount() > 0;
        }
        CHECK(increases >= 1);
        CHECK(maxJump <= 2 * 10); // never a double count: at most two emblems in one sub-step
        CHECK(sawPop);
        CHECK(game.score() == lastScore);
        // The score is monotonic and survives the game-over screen, and resets with the run.
        game.endRun();
        advance(game, 10);
        CHECK(game.score() == lastScore);
        game.update(kDt, Input{.menu = {.confirm = true}});
        CHECK(game.score() == 0);
    }
    SECTION("an item is never collected twice: the pool count only ever drops by what was scored") {
        const std::optional<std::uint32_t> seed = seedThatScores(600);
        REQUIRE(seed.has_value());
        Game game = makeGame(seed.value_or(1));
        game.setGhost(true);
        int collected = 0;
        for (int i = 0; i < 600; ++i) {
            const int before = game.score();
            game.update(kDt, Input{});
            if (game.score() > before) {
                ++collected; // one update may take a whole row, counted as one event here
            }
        }
        CHECK(collected >= 1);
        CHECK(game.score() >= collected); // every event is worth at least a coin
    }
    SECTION("the HUD grows with the score") {
        const std::optional<std::uint32_t> seed = seedThatScores(600);
        REQUIRE(seed.has_value());
        Game game = makeGame(seed.value_or(1));
        game.setGhost(true);
        advance(game, 600);
        REQUIRE(game.score() > 0);
        renderer.beginFrame(1280, 720, game.camera());
        game.render(renderer);
        const int hud = renderer.endFrame().hudElements;
        const std::size_t distanceDigits =
            Hud::digitsOf(static_cast<int>(game.distance()), scratchDigits());
        const std::size_t scoreDigits = Hud::digitsOf(game.score(), scratchDigits());
        CHECK(static_cast<std::size_t>(hud) == distanceDigits + 1 + scoreDigits);
    }
}

// ------------------------------------------------------------------ M2.9: difficulty
TEST_CASE("Speed follows the difficulty curve and resets on restart", "[game][assets]") {
    fakegl::install();
    Game game = makeGame(3);
    const game::DifficultyTuning curve{};
    CHECK(game.speed() == curve.baseSpeed);

    // Drive the player through the start chunks: the speed rises with distance.
    advance(game, 60 * 2);
    REQUIRE(game.state() == GameState::Running);
    // speed() is the value used for this frame's move, computed from the distance *before* the
    // move, so it trails speedAt(distance()) by one frame of ramp: well under 0.01 m/s.
    CHECK_THAT(game.speed(), Catch::Matchers::WithinAbs(
                                 static_cast<double>(curve.speedAt(game.distance())), 1e-2));
    CHECK(game.speed() > curve.baseSpeed);
    // Faster than the constant 8 m/s of M2.3-M2.8 would have gone in the same time.
    CHECK(game.distance() > 2.0F * curve.baseSpeed);

    game.endRun();
    const float frozen = game.speed();
    advance(game, 30);
    CHECK(game.speed() == frozen);
    game.update(kDt, Input{.menu = {.confirm = true}});
    CHECK(game.speed() == curve.baseSpeed);
}

TEST_CASE("Ghost mode runs through obstacles and outlives a restart", "[game][assets]") {
    fakegl::install();
    constexpr std::uint32_t kSeed = 7; // a passive run dies within a minute (see above)
    Game game = makeGame(kSeed);
    CHECK_FALSE(game.ghost()); // off by default
    game.setGhost(true);
    CHECK(game.ghost());

    // Straight through everything: a passive run that ends within a minute without ghost mode
    // survives a minute with it and keeps going; obstacles are still spawned and drawn.
    advance(game, 60 * 60);
    CHECK(game.state() == GameState::Running);
    CHECK(game.distance() > 400.0F); // not -z: the origin is rebased every 480 m
    CHECK(game.obstacles().liveCount() > 0);

    SECTION("F1 and the overlay still work; a game over still comes from endRun") {
        game.update(kDt, Input{.toggleInspect = true});
        CHECK(game.inspector().active());
        Renderer renderer = makeRenderer();
        renderer.beginFrame(1280, 720, game.camera());
        game.render(renderer);
        const FrameStats stats = renderer.endFrame();
        CHECK(stats.submitted > 0);
        CHECK(static_cast<std::size_t>(stats.wireframes) == 1 + game.obstacles().liveCount());
        game.endRun();
        CHECK(game.state() == GameState::GameOver);
    }
    SECTION("restart keeps ghost mode: it is a session setting, not run state") {
        game.endRun();
        game.update(kDt, Input{.menu = {.confirm = true}});
        CHECK(game.ghost());
        advance(game, 60 * 60);
        CHECK(game.state() == GameState::Running);
    }
    SECTION("switching it off mid-run restores collisions") {
        game.setGhost(false);
        (void)runUntilOver(game, 60 * 120);
        CHECK(game.state() == GameState::GameOver);
        CHECK(game.obstacles().hit(game.player().box()) != nullptr);
    }
}

TEST_CASE("Sub-stepping keeps collision honest at the clamped dt", "[game][assets]") {
    fakegl::install();
    // The thinnest kit obstacle is the 0.3 m low bar; with the 0.4 m player box the overlap
    // window along z is 0.7 m, so a sub-step of kMaxStep can never leap it, while one clamped
    // frame at the speed cap moves 0.8 m and could.
    STATIC_CHECK(Game::kMaxStep < 0.3F + game::Player::kSize.z);
    STATIC_CHECK(game::DifficultyTuning{}.maxSpeed * engine::FrameTimer::kMaxDelta >
                 0.3F + game::Player::kSize.z);

    // Passive runs at the clamped dt: each must end with the player box still inside the
    // obstacle it met, never past it.
    for (const std::uint32_t seed : {1U, 2U, 3U, 4U, 5U}) {
        Game game = makeGame(seed);
        INFO("seed " << seed);
        (void)runUntilOver(game, 4000, engine::FrameTimer::kMaxDelta);
        REQUIRE(game.state() == GameState::GameOver);
        const Obstacle* hit = game.obstacles().hit(game.player().box());
        REQUIRE(hit != nullptr);
        CHECK(game.player().box().overlaps(hit->box));
        CHECK(hit == firstObstacleInLane(game, 0));
    }
}

// ------------------------------------------------------------------ cleanup: GameTuning
TEST_CASE("Game::create takes the run's tuning; the defaults are the shipped game",
          "[game][assets]") {
    fakegl::install();
    // A tuning whose run can never end: nothing to hit.
    game::GameTuning clear = shippedTuning();
    clear.difficulty.obstacleDensityStart = 0.0F;
    clear.difficulty.obstacleDensityEnd = 0.0F;

    SECTION("a default tuning is the same run as no tuning at all") {
        Game plain = makeGame(5);
        Game tuned = makeGame(5, shippedTuning());
        CHECK(tuned.obstacles().liveCount() == plain.obstacles().liveCount());
        advance(plain, 120);
        advance(tuned, 120);
        CHECK(tuned.distance() == plain.distance());
        CHECK(tuned.speed() == plain.speed());
        CHECK(tuned.state() == plain.state());
        CHECK(tuned.score() == plain.score());
        CHECK(tuned.obstacles().liveCount() == plain.obstacles().liveCount());
    }
    SECTION("density 0: no obstacle ever, and a passive run outlives a minute") {
        Game game = makeGame(7, clear);
        CHECK(game.obstacles().liveCount() == 0);
        CHECK(runUntilOver(game, 60 * 60) == 60 * 60);
        CHECK(game.state() == GameState::Running);
        CHECK(game.obstacles().liveCount() == 0);
        CHECK(game.distance() > 400.0F);
    }
    SECTION("density 1: more obstacles than the shipped curve lays, and a passive run ends") {
        game::GameTuning dense = shippedTuning();
        dense.difficulty.obstacleDensityStart = 1.0F;
        dense.difficulty.obstacleDensityEnd = 1.0F;
        Game game = makeGame(7, dense);
        const Game stock = makeGame(7);
        CHECK(game.obstacles().liveCount() > stock.obstacles().liveCount());
        (void)runUntilOver(game, 60 * 60);
        CHECK(game.state() == GameState::GameOver);
    }
    SECTION("the speed curve is the tuning's") {
        game::GameTuning slow = clear;
        slow.difficulty.baseSpeed = 3.0F;
        slow.difficulty.maxSpeed = 3.0F;
        Game game = makeGame(1, slow);
        CHECK(game.speed() == 3.0F);
        advance(game, 60); // one second
        CHECK(game.speed() == 3.0F);
        CHECK(std::fabs(game.distance() - 3.0F) < 1e-2F);
    }
    SECTION("the jump is the tuning's") {
        game::GameTuning high = clear;
        high.player.jumpHeight = 1.5F; // jump top 1.3 m: the stacks still need dodging
        Game game = makeGame(1, high);
        CHECK(game.player().tuning().jumpHeight == 1.5F);
        const float floor = game.player().y();
        game.update(kDt, Input{.play = {.jump = true}});
        float apex = 0.0F;
        for (int i = 0; i < 60 && game.player().state() == PlayerState::Airborne; ++i) {
            apex = std::max(apex, game.player().y() - floor);
            game.update(kDt, Input{});
        }
        CHECK(apex > 1.4F);
        CHECK(apex < 1.55F);
    }
    SECTION("the jump also decides what is jumpable: one that clears every obstacle is refused") {
        // At 2.5 m no kit obstacle needs dodging, so the patterns cannot be filled. create
        // prints the reason and fails instead of starting an unlosable run.
        game::GameTuning tall = shippedTuning();
        tall.player.jumpHeight = 2.5F;
        CHECK_FALSE(Game::create(platform::fs::assetRoot(), 1, tall).has_value());
    }
    SECTION("the generator rules are the tuning's: a long flat start keeps every slot level") {
        game::GameTuning flat = clear;
        flat.generator.flatStart = static_cast<int>(game::Track::kChunkCount);
        for (const std::uint32_t seed : {1U, 2U, 3U, 4U, 5U, 6U}) {
            const Game game = makeGame(seed, flat);
            INFO("seed " << seed);
            for (const game::PlacedChunk& c : game.track().chunks()) {
                REQUIRE(c.prefab != nullptr);
                CHECK(c.prefab->exitY == 0.0F);
                CHECK(c.baseY == 0.0F);
            }
        }
    }
}

TEST_CASE("Game::applyTuning takes effect mid-run: the next frame or the next restart",
          "[game][assets]") {
    fakegl::install();
    // Nothing to hit, so a run never ends on its own.
    game::GameTuning clear = shippedTuning();
    clear.difficulty.obstacleDensityStart = 0.0F;
    clear.difficulty.obstacleDensityEnd = 0.0F;

    SECTION("the defaults applied to a stock game change nothing") {
        Game plain = makeGame(5);
        Game tuned = makeGame(5);
        advance(plain, 60);
        advance(tuned, 60);
        tuned.applyTuning(shippedTuning());
        advance(plain, 120);
        advance(tuned, 120);
        CHECK(tuned.distance() == plain.distance());
        CHECK(tuned.speed() == plain.speed());
        CHECK(tuned.state() == plain.state());
        CHECK(tuned.obstacles().liveCount() == plain.obstacles().liveCount());
    }
    SECTION("the speed curve switches on the next frame") {
        Game game = makeGame(3);
        advance(game, 60);
        REQUIRE(game.state() == GameState::Running);
        game::GameTuning slow = clear;
        slow.difficulty.baseSpeed = 3.0F;
        slow.difficulty.maxSpeed = 3.0F;
        game.applyTuning(slow);
        const float before = game.distance();
        game.update(kDt, Input{});
        CHECK(game.speed() == 3.0F);
        CHECK_THAT(static_cast<double>(game.distance() - before),
                   Catch::Matchers::WithinAbs(3.0 * static_cast<double>(kDt), 1e-4));
    }
    SECTION("the jump and the jumpable kinds switch together, as if created that way") {
        game::GameTuning high = clear;
        high.player.jumpHeight = 2.1F; // jump top 1.9 m: the 1.8 m stacks and the kiosk turn
                                       // Jump, the 2 m banner stays a Dodge
        const Game stock = makeGame(1);
        const Game reference = makeGame(1, high);
        Game game = makeGame(1);
        game.applyTuning(high);
        CHECK(game.player().tuning().jumpHeight == 2.1F);

        const std::span<const game::ObstacleSpec> kinds = game.obstacles().specs();
        REQUIRE(kinds.size() == reference.obstacles().specs().size());
        REQUIRE(kinds.size() == stock.obstacles().specs().size());
        bool reclassified = false;
        for (std::size_t i = 0; i < kinds.size(); ++i) {
            INFO("spec " << i);
            CHECK(kinds[i].cellKind == reference.obstacles().specs()[i].cellKind);
            reclassified =
                reclassified || kinds[i].cellKind != stock.obstacles().specs()[i].cellKind;
        }
        CHECK(reclassified); // a higher jump makes at least one Dodge kind jumpable

        const float floor = game.player().y();
        game.update(kDt, Input{.play = {.jump = true}});
        float apex = 0.0F;
        for (int i = 0; i < 60 && game.player().state() == PlayerState::Airborne; ++i) {
            apex = std::max(apex, game.player().y() - floor);
            game.update(kDt, Input{});
        }
        CHECK(apex > 1.95F);
        CHECK(apex < 2.15F);
    }
    SECTION("the opening and the generator rules wait for the restart") {
        Game game = makeGame(7);
        game::GameTuning late = shippedTuning();
        late.spawn.openingMeters = 60.0F;
        late.generator.flatStart = static_cast<int>(game::Track::kChunkCount);
        game.applyTuning(late);

        // The field already laid stays as it is: something sits inside the new opening.
        const auto nearestLive = [](const Game& run) {
            float nearest = 1.0e9F;
            for (const game::Obstacle& o : run.obstacles().items()) {
                if (o.live) {
                    nearest = std::min(nearest, -o.position.z);
                }
            }
            return nearest;
        };
        CHECK(nearestLive(game) >= game::SpawnTuning{}.openingMeters);
        CHECK(nearestLive(game) < 60.0F);

        game.restart();
        REQUIRE(game.obstacles().liveCount() > 0);
        CHECK(nearestLive(game) >= 60.0F);
        for (const game::PlacedChunk& c : game.track().chunks()) {
            REQUIRE(c.prefab != nullptr);
            CHECK(c.prefab->exitY == 0.0F);
            CHECK(c.baseY == 0.0F);
        }
    }
    SECTION("applied on the game-over screen, everything shows in the run the restart starts") {
        Game game = makeGame(7);
        advance(game, 30);
        game.endRun();
        REQUIRE(game.state() == GameState::GameOver);
        game::GameTuning late = shippedTuning();
        late.difficulty.baseSpeed = 3.0F;
        late.difficulty.maxSpeed = 3.0F;
        late.spawn.openingMeters = 60.0F;
        late.generator.flatStart = static_cast<int>(game::Track::kChunkCount);
        game.applyTuning(late);
        advance(game, 10); // game over ignores the frames, as before
        CHECK(game.state() == GameState::GameOver);

        game.update(kDt, Input{.menu = {.confirm = true}});
        REQUIRE(game.state() == GameState::Running);
        CHECK(game.speed() == 3.0F);
        REQUIRE(game.obstacles().liveCount() > 0);
        for (const game::Obstacle& o : game.obstacles().items()) {
            if (o.live) {
                CHECK(-o.position.z >= 60.0F);
            }
        }
        for (const game::PlacedChunk& c : game.track().chunks()) {
            REQUIRE(c.prefab != nullptr);
            CHECK(c.prefab->exitY == 0.0F);
        }
        advance(game, 60);
        CHECK(game.speed() == 3.0F);
    }
    SECTION("applying tuning allocates nothing") {
        Game game = makeGame();
        advance(game, 2);
        const game::GameTuning shipped = shippedTuning(); // loading is not the thing measured
        const std::size_t before = g_allocations;
        game.applyTuning(clear);
        game.applyTuning(shipped);
        CHECK(g_allocations - before == 0);
    }
}

// ------------------------------------------------------------------ M4.10: daylight per slot
TEST_CASE("daylightLevel: outside light times the room's factor, never under the floor",
          "[game][light]") {
    using game::daylightLevel;
    using game::LightTuning;
    STATIC_CHECK(LightTuning{}.outside == 1.0F);
    STATIC_CHECK(LightTuning{}.floor == 0.15F);

    // Full day: the factor itself, once it clears the floor.
    STATIC_CHECK(daylightLevel(1.0F, LightTuning{}) == 1.0F);
    STATIC_CHECK(daylightLevel(0.71F, LightTuning{}) == 0.71F);
    STATIC_CHECK(daylightLevel(0.26F, LightTuning{}) == 0.26F);
    STATIC_CHECK(daylightLevel(0.15F, LightTuning{}) == 0.15F);
    STATIC_CHECK(daylightLevel(0.1F, LightTuning{}) == 0.15F); // a closed room: lamps and floor
    STATIC_CHECK(daylightLevel(0.0F, LightTuning{}) == 0.15F);

    // The outside level scales what comes in; the floor does not move with it.
    constexpr LightTuning dusk{.outside = 0.5F, .floor = 0.15F};
    STATIC_CHECK(daylightLevel(1.0F, dusk) == 0.5F);
    STATIC_CHECK(daylightLevel(0.5F, dusk) == 0.25F);
    STATIC_CHECK(daylightLevel(0.2F, dusk) == 0.15F);
    constexpr LightTuning night{.outside = 0.0F, .floor = 0.15F};
    STATIC_CHECK(daylightLevel(1.0F, night) == 0.15F); // open sky at night is as dark as a cellar
    constexpr LightTuning noFloor{.outside = 1.0F, .floor = 0.0F};
    STATIC_CHECK(daylightLevel(0.0F, noFloor) == 0.0F);
    constexpr LightTuning flooded{.outside = 1.0F, .floor = 1.0F};
    STATIC_CHECK(daylightLevel(0.0F, flooded) == 1.0F);
    SUCCEED("checked at compile time");
}

TEST_CASE("Game::render hands the renderer one brightness zone per slot", "[game][assets]") {
    fakegl::install();
    Renderer renderer = makeRenderer();
    Game game = makeGame(31);
    game.setGhost(true);
    const game::LightTuning light = shippedTuning().light;

    // (zStart, zEnd, level) per slot, in z order, from the ring and from the fake driver. The
    // level is the prefab's daylight factor through daylightLevel, with the outside level the
    // sky has at this time of day (M4.10b): nothing is stored per slot.
    const auto expectedWith = [&](const game::LightTuning& tuning) {
        const game::LightTuning now = lightAt(game, tuning);
        std::vector<math::Vec3> out;
        for (const game::PlacedChunk& c : game.track().chunks()) {
            out.push_back(
                math::Vec3(c.zStart, c.zEnd(), game::daylightLevel(c.prefab->daylightFactor, now)));
        }
        std::ranges::sort(out, {}, &math::Vec3::x);
        return out;
    };
    const auto expected = [&] { return expectedWith(light); };
    const auto uploaded = [] {
        std::vector<math::Vec3> out(g.brightnessZones.data(),
                                    g.brightnessZones.data() + g.brightnessZoneUpload);
        std::ranges::sort(out, {}, &math::Vec3::x);
        return out;
    };
    const auto frame = [&] {
        renderer.beginFrame(1280, 720, game.camera());
        game.render(renderer);
        (void)renderer.endFrame();
    };

    frame();
    CHECK(g.brightnessZoneUpload == game::Track::kChunkCount);
    CHECK(uploaded() == expected());
    // The count goes up for the solids and back to 0 for the overlay and HUD passes.
    REQUIRE(g.brightnessZoneCounts.size() == 2);
    CHECK(std::cmp_equal(g.brightnessZoneCounts[0], game::Track::kChunkCount));
    CHECK(g.brightnessZoneCounts[1] == 0);

    SECTION("a run opens under open sky: the three start slots are at full daylight") {
        for (const game::PlacedChunk& c : game.track().chunks()) {
            REQUIRE(c.prefab != nullptr);
            if (c.zStart >= -2.0F * game::ChunkPrefab::kLength) {
                INFO(c.prefab->name << " at " << c.zStart);
                CHECK(c.prefab->hasTag("start"));
                CHECK(c.prefab->exitY == 0.0F);
                CHECK(c.prefab->daylightFactor == 1.0F);
            }
        }
        for (const std::uint32_t seed : {1U, 2U, 3U, 7U, 42U, 1000U}) {
            const Game other = makeGame(seed);
            INFO("seed " << seed);
            CHECK(other.track().chunkAt(-1.0F)->prefab->daylightFactor == 1.0F);
            CHECK(other.track().chunkAt(-13.0F)->prefab->daylightFactor == 1.0F);
        }
    }
    SECTION("the zones follow the ring through a run and a restart, rooms of every kind") {
        std::set<float> levels;
        for (int second = 0; second < 40; ++second) {
            advance(game, 60);
            frame();
            REQUIRE(uploaded() == expected());
            for (std::size_t i = 0; i < g.brightnessZoneUpload; ++i) {
                levels.insert(g.brightnessZones[i].z);
            }
        }
        // Closed rooms sit on the floor; everything else moves with the sun, never above 1.
        CHECK(levels.contains(light.floor));
        CHECK(levels.size() >= 4);
        for (const float level : levels) {
            CHECK(level >= light.floor);
            CHECK(level <= 1.0F);
        }
        game.restart();
        g.brightnessZoneCounts.clear();
        frame();
        CHECK(g.brightnessZoneUpload == game::Track::kChunkCount);
        CHECK(uploaded() == expected());
        CHECK(g.brightnessZoneCounts.size() == 2);
    }
    SECTION("applyTuning: the outside level and the floor show in the next frame") {
        advance(game, 600); // ten seconds in: rooms of several kinds in the ring
        game::GameTuning tuning = shippedTuning();
        tuning.light = game::LightTuning{.outside = 0.5F, .floor = 0.05F};
        game.applyTuning(tuning);
        frame();
        CHECK(uploaded() == expectedWith(tuning.light));
        CHECK(uploaded() != expected());

        tuning.light = game::LightTuning{.outside = 0.0F, .floor = 0.2F}; // night
        game.applyTuning(tuning);
        frame();
        for (std::size_t i = 0; i < g.brightnessZoneUpload; ++i) {
            CHECK(g.brightnessZones[i].z == 0.2F);
        }
    }
}

// ------------------------------------------------------------------ M3.7c: point lights
namespace {

// A lamp or screen in the scene, placed by a chunk or standing on a spawned obstacle (M3.13):
// where it is in the world and how far down the track it sits from the player.
struct Lamp {
    math::Vec3 position;
    math::Vec3 color;
    float radius{0.0F};
    float dz{0.0F};
    bool onObstacle{false};
};

bool sameSpot(math::Vec3 a, math::Vec3 b) {
    return std::fabs(a.x - b.x) < 1e-3F && std::fabs(a.y - b.y) < 1e-3F &&
           std::fabs(a.z - b.z) < 1e-3F;
}

// Every lit asset in the scene, nearest to the player first: the placements in the ring through
// their own transform, and the live obstacles through theirs.
std::vector<Lamp> lampsInRing(const Game& game) {
    std::vector<Lamp> out;
    const float playerZ = game.player().position().z;
    for (const game::PlacedChunk& c : game.track().chunks()) {
        if (c.prefab == nullptr) {
            continue;
        }
        for (const game::Placement& p : c.prefab->placements) {
            if (p.kitAsset == nullptr || !p.kitAsset->light) {
                continue;
            }
            const math::Vec3 pos(p.position.x, c.baseY + p.position.y, c.zEnd() + p.position.z);
            const math::Mat4 model = math::translate(pos) * math::rotateY(math::radians(p.rotY)) *
                                     math::scale(math::Vec3(p.scale, p.scale, p.scale));
            const game::KitLight light = p.kitAsset->light.value_or(game::KitLight{});
            const math::Vec3 world = math::transformPoint(model, light.offset);
            out.push_back({.position = world,
                           .color = light.color,
                           .radius = light.radius,
                           .dz = std::fabs(world.z - playerZ)});
        }
    }
    for (const Obstacle& o : game.obstacles().items()) {
        const game::KitAsset* asset = game.obstacles().specOf(o).asset;
        if (!o.live || !asset->light) {
            continue; // a retired pool entry keeps its old position: it must not shine
        }
        const game::KitLight light = asset->light.value_or(game::KitLight{});
        const math::Vec3 world =
            math::transformPoint(game::ObstacleField::transformOf(o), light.offset);
        out.push_back({.position = world,
                       .color = light.color,
                       .radius = light.radius,
                       .dz = std::fabs(world.z - playerZ),
                       .onObstacle = true});
    }
    std::ranges::sort(out, {}, &Lamp::dz);
    return out;
}

// One frame through `renderer`, then the uploaded lights against lampsInRing: the nearest
// kMaxPointLights of them, each at its spot with its color and reach.
void drawAndCheckLights(Renderer& renderer, const Game& game) {
    renderer.beginFrame(1280, 720, game.camera());
    game.render(renderer);
    (void)renderer.endFrame();

    const std::vector<Lamp> lamps = lampsInRing(game);
    const std::size_t kept = std::min(lamps.size(), Renderer::kMaxPointLights);
    REQUIRE(g.pointLightUpload == kept);
    for (std::size_t i = 0; i < kept; ++i) {
        const math::Vec4 p = g.pointLightPositions[i];
        const auto lamp = std::ranges::find_if(
            lamps, [&](const Lamp& l) { return sameSpot(l.position, math::Vec3(p.x, p.y, p.z)); });
        REQUIRE(lamp != lamps.end());
        CHECK(lamp->radius == p.w);
        CHECK(lamp->color == g.pointLightColors[i]);
        if (kept < lamps.size()) {
            // Nothing kept sits farther from the player than the nearest one dropped.
            CHECK(lamp->dz <= lamps[kept].dz + 1e-3F);
        }
    }
}

// True when the last frame uploaded a light at `spot`.
bool uploadedAt(math::Vec3 spot) {
    for (std::size_t i = 0; i < g.pointLightUpload; ++i) {
        const math::Vec4 p = g.pointLightPositions[i];
        if (sameSpot(spot, math::Vec3(p.x, p.y, p.z))) {
            return true;
        }
    }
    return false;
}

// The shipped tuning with one single-row pattern at full density: `row` on every free metre the
// gap allows.
game::GameTuning onlyPattern(std::string_view row) {
    game::GameTuning tuning = shippedTuning();
    game::Pattern single{.rowCount = 1, .weight = 1, .gapSeconds = 0.6F};
    if (!game::parsePatternRow(row, single.rows[0])) {
        std::abort();
    }
    tuning.spawn.patterns = game::PatternSet{};
    tuning.spawn.patterns.items[0] = single;
    tuning.spawn.patterns.count = 1;
    tuning.difficulty.obstacleDensityStart = 1.0F;
    tuning.difficulty.obstacleDensityEnd = 1.0F;
    return tuning;
}

// The nearest live lit obstacle ahead of the player, or null.
const Obstacle* nearestLitObstacleAhead(const Game& game) {
    const Obstacle* nearest = nullptr;
    for (const Obstacle& o : game.obstacles().items()) {
        if (o.live && game.obstacles().specOf(o).asset->light && o.position.z < game.player().z() &&
            (nearest == nullptr || o.position.z > nearest->position.z)) {
            nearest = &o;
        }
    }
    return nearest;
}

} // namespace

TEST_CASE("Game::render hands the renderer the lamps and screens in the ring, nearest first",
          "[game][assets]") {
    fakegl::install();
    Renderer renderer = makeRenderer();
    Game game = makeGame(31);

    drawAndCheckLights(renderer, game);
    CHECK(g.pointLightUpload > 0); // the opening chunks have strip lights
    // The count goes up for the solids and back to 0 for the overlay and HUD passes.
    REQUIRE(g.pointLightCounts.size() == 2);
    CHECK(std::cmp_equal(g.pointLightCounts[0], g.pointLightUpload));
    CHECK(g.pointLightCounts[1] == 0);

    SECTION("the list follows the ring through a run and a restart") {
        advance(game, 240);
        drawAndCheckLights(renderer, game);
        game.restart();
        drawAndCheckLights(renderer, game);
    }
}

// ------------------------------------------------------------------ M3.13: lights on obstacles
TEST_CASE("A spawned obstacle with a light shines like a placed one", "[game][assets]") {
    fakegl::install();
    Renderer renderer = makeRenderer();
    // Dodges on every metre the gap allows: indoors one in four is the kiosk, the only obstacle
    // with a `light` line in kit.txt. Ghost mode, so the run goes on through them.
    Game game = makeGame(31, onlyPattern(".D."));
    game.setGhost(true);

    // Run until a kiosk stands a few metres ahead: near enough to be among the nearest 64
    // lights whatever the ring holds.
    const Obstacle* kiosk = nullptr;
    for (int step = 0; step < 60 * 120; ++step) { // two minutes at most
        kiosk = nearestLitObstacleAhead(game);
        if (kiosk != nullptr && game.player().z() - kiosk->position.z < 6.0F) {
            break;
        }
        game.update(kDt, Input{});
    }
    REQUIRE(kiosk != nullptr);
    REQUIRE(game.player().z() - kiosk->position.z < 6.0F);
    REQUIRE(game.state() == GameState::Running);
    const game::KitAsset* asset = game.obstacles().specOf(*kiosk).asset;
    const game::KitLight light = asset->light.value_or(game::KitLight{});
    INFO(asset->name << " at z " << kiosk->position.z << ", player at " << game.player().z());

    SECTION("its light is uploaded at the piece's position plus the model-space offset") {
        drawAndCheckLights(renderer, game);
        const math::Vec3 spot = kiosk->position + light.offset; // obstacles are not rotated
        REQUIRE(light.offset != math::Vec3(0.0F, 0.0F, 0.0F));  // or the offset proves nothing
        CHECK(uploadedAt(spot));
        CHECK_FALSE(uploadedAt(kiosk->position)); // not at the pivot on the floor
        // The kit's own numbers: the screen's glow, 1.2 m up and in front of it.
        CHECK(asset->name == "kiosk");
        CHECK(light.radius == 2.0F);
        const std::vector<Lamp> lamps = lampsInRing(game);
        CHECK(std::ranges::any_of(lamps, &Lamp::onObstacle));
    }
    SECTION("a piece behind the player, retired to the pool, stops shining") {
        const math::Vec3 spot = kiosk->position + light.offset;
        const float z = kiosk->position.z;
        for (int step = 0; step < 60 * 20 && kiosk->live; ++step) {
            game.update(kDt, Input{});
        }
        REQUIRE_FALSE(kiosk->live);
        REQUIRE(kiosk->position.z == z); // the pool entry still holds the old position
        drawAndCheckLights(renderer, game);
        CHECK_FALSE(uploadedAt(spot));
    }
    SECTION("the lights follow their pieces across an origin rebase") {
        while (game.distance() < Game::kRebaseDistance + 60.0F) {
            game.update(kDt, Input{});
        }
        REQUIRE(game.player().z() > -Game::kRebaseDistance); // the world did shift back
        drawAndCheckLights(renderer, game);
        const Obstacle* ahead = nearestLitObstacleAhead(game);
        REQUIRE(ahead != nullptr);
        if (game.player().z() - ahead->position.z < 30.0F) {
            CHECK(uploadedAt(ahead->position + light.offset));
        }
    }
    SECTION("every frame of a long run uploads exactly the lights in the scene") {
        for (int round = 0; round < 20; ++round) {
            advance(game, 120); // two seconds
            drawAndCheckLights(renderer, game);
        }
    }
}

TEST_CASE("A run without lit obstacles uploads the chunks' lights and nothing else",
          "[game][assets]") {
    fakegl::install();
    Renderer renderer = makeRenderer();
    Game game = makeGame(31, onlyPattern(".j.")); // hops only: no kiosk can spawn
    game.setGhost(true);
    for (int round = 0; round < 10; ++round) {
        advance(game, 120); // two seconds
        const std::vector<Lamp> lamps = lampsInRing(game);
        CHECK(std::ranges::none_of(lamps, &Lamp::onObstacle));
        REQUIRE(game.obstacles().liveCount() > 0);
        drawAndCheckLights(renderer, game);
    }
}

// ------------------------------------------------------------------ M4.6: the post pass
TEST_CASE("A game frame goes through the off-screen target and one post pass", "[game][assets]") {
    fakegl::install();
    Renderer renderer = makeRenderer();
    Game game = makeGame(31);
    advance(game, 30);

    constexpr int kFrames = 5;
    for (int i = 0; i < kFrames; ++i) {
        renderer.beginFrame(1280, 720, game.camera());
        game.render(renderer);
        (void)renderer.endFrame();
        advance(game, 1);
    }
    // One target for the five frames, cleared each time; the window itself is never cleared.
    CHECK(g.liveFramebuffers.size() == 1);
    CHECK(g.clearsOfTarget == kFrames);
    CHECK(g.clearsOfWindow == 0);
    CHECK(g.boundFramebuffer == 0);
    // The sky and the scene into the target, then one post triangle per frame onto the window.
    CHECK(g.skyDraws == kFrames);
    CHECK(g.postDraws == kFrames);
    CHECK(g.postDrawsWithDepthTest == 0);
    CHECK(g.postDrawsBeforeScene == 0);
    CHECK(g.drawsToTarget > 0);
    // The HUD (the distance and the score) is drawn onto the window, after the post pass: the
    // digits are not graded or vignetted with the scene.
    CHECK(g.drawsToWindow > 0);
    CHECK(g.overlayDrawsBeforePost == 0);
    CHECK(g.drawsToWindow + g.drawsToTarget == g.drawCalls);

    SECTION("the game's own look: a soft vignette, a little more color and contrast, no tint") {
        // Game::kPost: first numbers, not yet tuned by play.
        CHECK(g.lastVignette == Game::kPost.vignette);
        CHECK(g.lastSaturation == Game::kPost.saturation);
        CHECK(g.lastContrast == Game::kPost.contrast);
        CHECK(g.lastTint == Game::kPost.tint);
        STATIC_CHECK(Game::kPost.vignette > 0.0F); // there is a look to see
        STATIC_CHECK(Game::kPost.tint == math::Vec3(1.0F, 1.0F, 1.0F));
        // A look, not an effect: mild enough that the palette still reads as the palette.
        STATIC_CHECK(Game::kPost.vignette <= 0.6F);
        STATIC_CHECK(Game::kPost.saturation >= 1.0F);
        STATIC_CHECK(Game::kPost.saturation <= 1.5F);
        STATIC_CHECK(Game::kPost.contrast >= 1.0F);
        STATIC_CHECK(Game::kPost.contrast <= 1.3F);
    }
    SECTION("the run is drawn with an outline that is gone before the fog closes (M4.6c)") {
        CHECK(g.lastOutline == Game::kPost.outline);
        CHECK(g.lastOutlineStart == Game::kPost.outlineStart);
        CHECK(g.lastOutlineEnd == Game::kPost.outlineEnd);
        STATIC_CHECK(Game::kPost.outline > 0.0F);
        STATIC_CHECK(Game::kPost.outline <= 1.0F);
        STATIC_CHECK(Game::kPost.outlineStart > 0.0F);
        STATIC_CHECK(Game::kPost.outlineStart < Game::kPost.outlineEnd);
        // Far lines pack into a tangle at the end of the track: none where the fog is full.
        STATIC_CHECK(Game::kPost.outlineEnd <= Game::kFogEnd);
        // Depth becomes metres with the chase camera's own clip planes.
        CHECK(g.lastNear == game.camera().zNear);
        CHECK(g.lastFar == game.camera().zFar);
        CHECK(g.lastFar == Game::kFarPlane);
        CHECK(g.lastDepthUnit >= 2); // not the palette's or the mask's unit
    }
    SECTION("each screen has its own picture: the post settings follow the state") {
        const auto frame = [&] {
            renderer.beginFrame(1280, 720, game.camera());
            game.render(renderer);
            (void)renderer.endFrame();
        };
        const auto uploaded = [&](const engine::PostSettings& post) {
            frame();
            return g.lastVignette == post.vignette && g.lastSaturation == post.saturation &&
                   g.lastContrast == post.contrast && g.lastTint == post.tint &&
                   g.lastOutline == post.outline && g.lastOutlineStart == post.outlineStart &&
                   g.lastOutlineEnd == post.outlineEnd;
        };
        CHECK(&Game::postOf(GameState::Running) == &Game::kPost);
        CHECK(&Game::postOf(GameState::Menu) == &Game::kScreenPost);
        CHECK(&Game::postOf(GameState::Paused) == &Game::kScreenPost);
        CHECK(&Game::postOf(GameState::GameOver) == &Game::kGameOverPost);

        REQUIRE(game.state() == GameState::Running);
        CHECK(uploaded(Game::kPost));
        game.update(kDt, kEscape);
        REQUIRE(game.state() == GameState::Paused);
        CHECK(uploaded(Game::kScreenPost));
        game.update(kDt, kConfirm); // resumed: the run's look is back
        CHECK(uploaded(Game::kPost));
        game.endRun();
        REQUIRE(game.state() == GameState::GameOver);
        CHECK(uploaded(Game::kGameOverPost));
        game.update(kDt, kConfirm); // retried: the run's look again
        REQUIRE(game.state() == GameState::Running);
        CHECK(uploaded(Game::kPost));
    }
    SECTION("a screen's picture steps back from the run's, and game over leans red") {
        // M4.17c: the panel carries the text, so the picture beside it only has to be calmer
        // than the run's: darker, no more vivid, and still in colour. Before the panel it had
        // to be dark and gray enough for white text to read on it.
        constexpr math::Vec3 screen = Game::kScreenPost.tint;
        STATIC_CHECK(screen.x == screen.y); // gray: no color cast behind the menu and the pause
        STATIC_CHECK(screen.y == screen.z);
        STATIC_CHECK(screen.x >= 0.5F);  // the scene is still there to look at
        STATIC_CHECK(screen.x <= 0.85F); // and plainly darker than the run's 1
        STATIC_CHECK(Game::kScreenPost.saturation < Game::kPost.saturation);
        STATIC_CHECK(Game::kScreenPost.saturation >= 0.5F); // in colour
        STATIC_CHECK(Game::kScreenPost.vignette >= Game::kPost.vignette);

        constexpr math::Vec3 over = Game::kGameOverPost.tint;
        STATIC_CHECK(over.x > over.y); // a lean to red, not a red screen
        STATIC_CHECK(over.y == over.z);
        STATIC_CHECK(over.x < 1.5F * over.y);
        STATIC_CHECK(over.x <= screen.x); // no channel brighter than behind the pause
        STATIC_CHECK(over.y > 0.0F);
        STATIC_CHECK(Game::kGameOverPost.saturation < Game::kScreenPost.saturation);
        STATIC_CHECK(Game::kGameOverPost.saturation > 0.0F); // the fallen runner keeps its colour
    }
    SECTION("the inspect mode shows the true palette: no vignette, no grade") {
        const auto frame = [&] {
            renderer.beginFrame(1280, 720, game.camera());
            game.render(renderer);
            (void)renderer.endFrame();
        };
        game.update(kDt, Input{.toggleInspect = true});
        REQUIRE(game.inspector().active());
        frame();
        CHECK(g.lastVignette == 0.0F);
        CHECK(g.lastSaturation == 1.0F);
        CHECK(g.lastContrast == 1.0F);
        CHECK(g.lastTint == math::Vec3(1.0F, 1.0F, 1.0F));
        CHECK(g.lastOutline == 0.0F); // and no line: the walk shows the meshes as they are

        game.update(kDt, Input{.toggleInspect = true}); // and the look is back with the run
        REQUIRE_FALSE(game.inspector().active());
        frame();
        CHECK(g.lastVignette == Game::kPost.vignette);
        CHECK(g.lastSaturation == Game::kPost.saturation);

        game.endRun(); // the walk lifts a screen's picture as well, in any state
        game.update(kDt, Input{.toggleInspect = true});
        REQUIRE(game.inspector().active());
        frame();
        CHECK(g.lastVignette == 0.0F);
        CHECK(g.lastSaturation == 1.0F);
        CHECK(g.lastContrast == 1.0F);
        CHECK(g.lastTint == math::Vec3(1.0F, 1.0F, 1.0F));
    }
}

// ------------------------------------------------------------------ M4.2: the blend between steps
TEST_CASE("Game blends the feet and the chase camera between the last two steps",
          "[game][assets][step]") {
    fakegl::install();
    Renderer renderer = makeRenderer();
    Game game = makeGame(7);
    advance(game, 60);
    REQUIRE(game.state() == GameState::Running);

    const engine::Camera stepStart = game.camera();
    const math::Vec3 feetStart = game.player().position();
    game.update(kDt, Input{.play = {.right = true}});
    const math::Vec3 feetEnd = game.player().position();
    REQUIRE(feetEnd.z < feetStart.z);
    REQUIRE(feetEnd.x > feetStart.x);
    const float dz = feetEnd.z - feetStart.z;

    SECTION("alpha 0 is where the step started, alpha 1 where it ended") {
        CHECK(game.camera(0.0F).position == stepStart.position);
        CHECK(game.camera(0.0F).target == stepStart.target);

        const engine::Camera end = game.camera(1.0F);
        const float floor = game.track().floorAt(feetEnd.z);
        CHECK_THAT(end.position.z, Catch::Matchers::WithinAbs(
                                       static_cast<double>(feetEnd.z + Game::kCameraBack), 1e-4));
        CHECK_THAT(end.position.y, Catch::Matchers::WithinAbs(
                                       static_cast<double>(floor + Game::kCameraHeight), 1e-4));
        CHECK_THAT(end.target.z, Catch::Matchers::WithinAbs(
                                     static_cast<double>(feetEnd.z - Game::kLookAhead), 1e-4));
        CHECK(game.camera().position == end.position); // the default is the current step
        CHECK(game.camera().target == end.target);
    }
    SECTION("in between, eye and target move in proportion") {
        for (const float alpha : {0.25F, 0.5F, 0.75F}) {
            const engine::Camera cam = game.camera(alpha);
            INFO("alpha " << alpha);
            CHECK_THAT(cam.position.z,
                       Catch::Matchers::WithinAbs(
                           static_cast<double>(stepStart.position.z + (dz * alpha)), 1e-4));
            CHECK_THAT(cam.target.z,
                       Catch::Matchers::WithinAbs(
                           static_cast<double>(stepStart.target.z + (dz * alpha)), 1e-4));
            CHECK(cam.position.x == 0.0F); // the camera stays on the centre line
            CHECK(cam.zFar == Game::kFarPlane);
            CHECK(cam.up == stepStart.up);
        }
    }
    SECTION("render moves only the runner and the cat, by the blended step") {
        const auto modelsAt = [&](float alpha) {
            g.modelMatrices.clear();
            renderer.beginFrame(1280, 720, game.camera(alpha));
            game.render(renderer, alpha);
            (void)renderer.endFrame();
            return g.modelMatrices;
        };
        const std::vector<math::Mat4> start = modelsAt(0.0F);
        const std::vector<math::Mat4> half = modelsAt(0.5F);
        const std::vector<math::Mat4> end = modelsAt(1.0F);
        REQUIRE(start.size() == end.size());
        REQUIRE(half.size() == end.size());

        // Column 3 is the translation: m[14] is z. The same scene is drawn in the same order.
        std::size_t moved = 0;
        for (std::size_t i = 0; i < end.size(); ++i) {
            const float shift = end[i].m[14] - start[i].m[14];
            if (shift == 0.0F) {
                CHECK(half[i].m[14] == end[i].m[14]); // a chunk, an obstacle, a coin, the HUD
                continue;
            }
            ++moved;
            CHECK_THAT(shift, Catch::Matchers::WithinAbs(static_cast<double>(dz), 1e-4));
            CHECK_THAT(half[i].m[14] - start[i].m[14],
                       Catch::Matchers::WithinAbs(static_cast<double>(dz * 0.5F), 1e-4));
        }
        CHECK(moved == CharacterRig::kPartCount + CompanionRig::kPartCount);
    }
    SECTION("render with the default alpha draws the current step") {
        g.modelMatrices.clear();
        renderer.beginFrame(1280, 720, game.camera());
        game.render(renderer);
        (void)renderer.endFrame();
        const std::vector<math::Mat4> byDefault = g.modelMatrices;

        g.modelMatrices.clear();
        renderer.beginFrame(1280, 720, game.camera(1.0F));
        game.render(renderer, 1.0F);
        (void)renderer.endFrame();
        REQUIRE(byDefault.size() == g.modelMatrices.size());
        for (std::size_t i = 0; i < byDefault.size(); ++i) {
            CHECK(byDefault[i].m == g.modelMatrices[i].m);
        }
    }
}

TEST_CASE("Game has nothing to blend across a restart, game over or the orbit walk",
          "[game][assets][step]") {
    fakegl::install();
    Game game = makeGame(7);
    game.setGhost(true); // four seconds in: far from the start line, whatever the seed laid
    advance(game, 240);
    REQUIRE(game.state() == GameState::Running);
    const float farZ = game.player().z();
    REQUIRE(farZ < -10.0F);

    const auto settled = [&] {
        return game.camera(0.0F).position == game.camera(1.0F).position &&
               game.camera(0.0F).target == game.camera(1.0F).target &&
               game.camera(0.5F).position == game.camera(1.0F).position;
    };

    SECTION("a fresh game starts on the chase camera, settled") {
        const Game fresh = makeGame(7);
        CHECK(fresh.camera(0.0F).position == fresh.camera(1.0F).position);
        CHECK_THAT(fresh.camera().position.z,
                   Catch::Matchers::WithinAbs(static_cast<double>(Game::kCameraBack), 1e-5));
        CHECK_THAT(fresh.camera().position.y,
                   Catch::Matchers::WithinAbs(static_cast<double>(Game::kCameraHeight), 1e-5));
        CHECK(fresh.camera().zFar == Game::kFarPlane);
    }
    SECTION("restart() jumps the camera back to the start line, no sweep") {
        game.restart();
        CHECK(settled());
        CHECK_THAT(game.camera(0.0F).position.z,
                   Catch::Matchers::WithinAbs(static_cast<double>(Game::kCameraBack), 1e-5));
    }
    SECTION("the restart key from game over does the same within its step") {
        game.endRun();
        advance(game, 3);
        game.update(kDt, Input{.menu = {.confirm = true}});
        REQUIRE(game.state() == GameState::Running);
        CHECK(settled());
        CHECK_THAT(game.camera(0.0F).position.z,
                   Catch::Matchers::WithinAbs(static_cast<double>(Game::kCameraBack), 1e-5));

        // The first step of the new run blends from the start line, not from the old run.
        game.update(kDt, Input{});
        CHECK_THAT(game.camera(0.0F).position.z,
                   Catch::Matchers::WithinAbs(static_cast<double>(Game::kCameraBack), 1e-5));
        CHECK(game.camera(1.0F).position.z < Game::kCameraBack);
        CHECK(game.camera(1.0F).position.z > Game::kCameraBack - 1.0F);
    }
    SECTION("game over: the frozen camera is the same at any alpha") {
        game.endRun();
        game.update(kDt, Input{});
        CHECK(settled());
        CHECK_THAT(game.camera(0.3F).position.z,
                   Catch::Matchers::WithinAbs(static_cast<double>(farZ + Game::kCameraBack), 1e-4));
    }
    SECTION("the orbit camera ignores alpha, and leaving it resumes settled") {
        game.update(kDt, Input{.toggleInspect = true});
        REQUIRE(game.inspector().active());
        const engine::Camera orbit = game.camera(1.0F);
        CHECK(game.camera(0.0F).position == orbit.position);
        CHECK(game.camera(0.5F).target == orbit.target);

        game.update(kDt, Input{.inspect = {.orbitYaw = 0.3F}});
        CHECK_FALSE(game.camera(1.0F).position == orbit.position);       // the orbit moved
        CHECK(game.camera(0.0F).position == game.camera(1.0F).position); // and is not blended

        game.update(kDt, Input{.toggleInspect = true});
        REQUIRE_FALSE(game.inspector().active());
        // The frame that leaves the walk already runs a step: alpha 0 is where the run paused.
        CHECK_THAT(game.camera(0.0F).position.z,
                   Catch::Matchers::WithinAbs(static_cast<double>(farZ + Game::kCameraBack), 1e-4));
    }
}

// ------------------------------------------------------------------ M4.5: origin rebase
namespace {

// How many things of `game` lie outside the ring's span around the player: a slot, a live
// obstacle or pickup, the camera. A stored z that an origin rebase forgot ends up here.
int outsideTheRing(const Game& game) {
    const float z = game.player().z();
    const float ring = static_cast<float>(game::Track::kChunkCount) * game::ChunkPrefab::kLength;
    const float behind = z + (2.0F * game::ChunkPrefab::kLength);
    const float ahead = z - ring - game::ChunkPrefab::kLength;
    const auto outside = [&](float at) { return at > behind || at < ahead ? 1 : 0; };
    int count = 0;
    for (const game::PlacedChunk& c : game.track().chunks()) {
        count += outside(c.zStart);
    }
    for (const Obstacle& o : game.obstacles().items()) {
        if (o.live) {
            count += outside(o.position.z) + outside(o.box.min.z) + outside(o.box.max.z) +
                     outside(o.slotZEnd);
        }
    }
    for (const game::Collectible& c : game.collectibles().items()) {
        count += c.live ? outside(c.position.z) : 0;
    }
    for (const float alpha : {0.0F, 0.5F, 1.0F}) {
        const engine::Camera cam = game.camera(alpha);
        count += cam.position.z < z || cam.position.z > z + Game::kCameraBack + 1.0F ? 1 : 0;
        count += cam.target.z > z + 1.0F || cam.target.z < z - Game::kLookAhead - 1.0F ? 1 : 0;
    }
    return count;
}

// How many live obstacles share a cell, or live pickups a spot: a slot filled twice.
int stackedPairs(const Game& game) {
    int count = 0;
    const std::span<const Obstacle> obstacles = game.obstacles().items();
    for (std::size_t i = 0; i < obstacles.size(); ++i) {
        for (std::size_t j = i + 1; j < obstacles.size(); ++j) {
            count += obstacles[i].live && obstacles[j].live &&
                             obstacles[i].lane == obstacles[j].lane &&
                             obstacles[i].position.z == obstacles[j].position.z
                         ? 1
                         : 0;
        }
    }
    const std::span<const game::Collectible> items = game.collectibles().items();
    for (std::size_t i = 0; i < items.size(); ++i) {
        for (std::size_t j = i + 1; j < items.size(); ++j) {
            count +=
                items[i].live && items[j].live && items[i].position == items[j].position ? 1 : 0;
        }
    }
    return count;
}

// Runs `game` until the step that rebases the origin: the player's z goes up instead of down.
void advanceToRebase(Game& game) {
    for (int i = 0; i < 60 * 120; ++i) {
        const float before = game.player().z();
        game.update(kDt, Input{});
        if (game.player().z() > before) {
            return;
        }
    }
    FAIL("no rebase in two minutes");
}

} // namespace

TEST_CASE("Game rebases the origin every kRebaseDistance and the run does not notice",
          "[game][assets][rebase]") {
    fakegl::install();
    STATIC_CHECK(Game::kRebaseDistance == 40.0F * game::ChunkPrefab::kLength);
    Game game = makeGame(7);
    game.setGhost(true);
    const game::DifficultyTuning curve = shippedTuning().difficulty;

    int rebases = 0;
    int distanceJumps = 0;
    int curveSteps = 0;
    int blendSweeps = 0;
    int strays = 0;
    int stacked = 0;
    int tooFar = 0;
    std::size_t allocations = 0;
    float previousZ = game.player().z();
    float previousDistance = game.distance();
    float previousSpeed = game.speed();
    int previousScore = game.score();
    int step = 0;
    while (game.distance() < 3.5F * Game::kRebaseDistance) {
        const std::size_t before = g_allocations;
        game.update(kDt, Input{});
        allocations += g_allocations - before;
        ++step;

        const float z = game.player().z();
        const float moved = game.distance() - previousDistance;
        distanceJumps += std::fabs(moved - (game.speed() * kDt)) > 1e-2F ? 1 : 0;
        curveSteps += game.speed() < previousSpeed || game.score() < previousScore ? 1 : 0;
        tooFar += z < -(Game::kRebaseDistance + 1.0F) || z > 0.0F ? 1 : 0;
        if (z > previousZ) {
            ++rebases;
            // The step went back by the shift less what it ran, and blends from one step behind.
            distanceJumps +=
                std::fabs((z - previousZ) - (Game::kRebaseDistance - moved)) > 1e-2F ? 1 : 0;
            const engine::Camera from = game.camera(0.0F);
            const engine::Camera to = game.camera(1.0F);
            blendSweeps += std::fabs((from.position.z - to.position.z) - moved) > 1e-2F ? 1 : 0;
            blendSweeps += std::fabs((from.target.z - to.target.z) - moved) > 1e-2F ? 1 : 0;
        }
        strays += outsideTheRing(game);
        if (step % 10 == 0 || z > previousZ) {
            stacked += stackedPairs(game);
        }
        previousZ = z;
        previousDistance = game.distance();
        previousSpeed = game.speed();
        previousScore = game.score();
    }
    REQUIRE(game.state() == GameState::Running);
    CHECK(rebases == 3);
    CHECK(distanceJumps == 0); // distance() grows by speed * dt through every rebase
    CHECK(curveSteps == 0);    // the speed curve and the score never step back
    CHECK(blendSweeps == 0);   // eye and target blend over one step, not over the shift
    CHECK(strays == 0);        // nothing left behind at the old coordinates
    CHECK(stacked == 0);       // no slot filled twice
    CHECK(tooFar == 0);        // the player never drifts past the shift
    CHECK(allocations == 0);

    CHECK(game.distance() > 3.0F * Game::kRebaseDistance);
    CHECK(game.player().z() > -Game::kRebaseDistance);
    CHECK(game.speed() == curve.maxSpeed); // far past the ramp, not back at its start
    CHECK(game.obstacles().liveCount() > 0);
    CHECK(game.collectibles().liveCount() > 0);
}

TEST_CASE("The step that rebases the origin draws the scene around the player",
          "[game][assets][rebase]") {
    fakegl::install();
    Renderer renderer = makeRenderer();
    Game game = makeGame(7);
    game.setGhost(true);
    advanceToRebase(game);
    const float z = game.player().z();
    REQUIRE(z > -1.0F);
    REQUIRE(game.distance() > Game::kRebaseDistance);

    const float ring = static_cast<float>(game::Track::kChunkCount) * game::ChunkPrefab::kLength;
    for (const float alpha : {0.0F, 0.5F, 1.0F}) {
        g.modelMatrices.clear();
        renderer.beginFrame(1280, 720, game.camera(alpha));
        game.render(renderer, alpha);
        const FrameStats stats = renderer.endFrame();
        INFO("alpha " << alpha);
        CHECK(stats.submitted > 9);

        // Column 3 is the translation: nothing is drawn 480 m away, runner and cat included.
        int farAway = 0;
        for (const math::Mat4& model : g.modelMatrices) {
            farAway += std::fabs(model.m[14] - z) > ring + 24.0F ? 1 : 0;
        }
        CHECK(farAway == 0);
        CHECK(g.lastCameraPosition.z >= z);
        CHECK(g.lastCameraPosition.z <= z + Game::kCameraBack + 1.0F);
    }
}

TEST_CASE("A restart after a rebase starts from zero again", "[game][assets][rebase]") {
    fakegl::install();
    Game game = makeGame(7);
    game.setGhost(true);
    advanceToRebase(game);
    advance(game, 600);
    REQUIRE(game.distance() > Game::kRebaseDistance + 100.0F);
    const float curveBase = shippedTuning().difficulty.baseSpeed;
    const auto nearestLive = [](const Game& run) {
        float nearest = 1.0e9F;
        for (const Obstacle& o : run.obstacles().items()) {
            if (o.live) {
                nearest = std::min(nearest, -o.position.z);
            }
        }
        return nearest;
    };

    SECTION("game over keeps the whole distance on the screen") {
        const float reached = game.distance();
        game.endRun();
        advance(game, 30);
        CHECK(game.distance() == reached);
        CHECK(game.distance() > -game.player().z() + Game::kRebaseDistance - 1.0F);
    }
    SECTION("restart(): distance 0, base speed, the opening kept clear, the ring at the start") {
        game.restart();
        CHECK(game.distance() == 0.0F);
        CHECK(game.player().z() == 0.0F);
        CHECK(game.speed() == curveBase);
        CHECK(backZ(game.track()) == 0.0F);
        REQUIRE(game.obstacles().liveCount() > 0);
        CHECK(nearestLive(game) >= game::SpawnTuning{}.openingMeters);
        CHECK(outsideTheRing(game) == 0);

        advance(game, 60);
        CHECK(game.distance() > 0.9F * curveBase);
        CHECK(game.distance() < 1.2F * curveBase); // one second in, on the start of the ramp
        CHECK_THAT(game.distance(),
                   Catch::Matchers::WithinAbs(static_cast<double>(-game.player().z()), 1e-5));
    }
    SECTION("the restart key from game over does the same") {
        game.endRun();
        game.update(kDt, Input{.menu = {.confirm = true}});
        REQUIRE(game.state() == GameState::Running);
        CHECK(game.distance() == 0.0F);
        CHECK(game.speed() == curveBase);
        CHECK(nearestLive(game) >= game::SpawnTuning{}.openingMeters);
    }
}

// ------------------------------------------------------------------ M4.7: menu, pause, game over
namespace {

// Everything a paused or waiting game must leave alone.
struct Frozen {
    float distance;
    float runTime;
    float speed;
    math::Vec3 player;
    int lane;
    int score;
    std::size_t obstacles;
    std::size_t pickups;
    math::Vec3 eye;
    std::uint32_t seed;

    friend bool operator==(const Frozen&, const Frozen&) = default;
};

Frozen freeze(const Game& game) {
    return Frozen{.distance = game.distance(),
                  .runTime = game.runTime(),
                  .speed = game.speed(),
                  .player = game.player().position(),
                  .lane = game.player().lane(),
                  .score = game.score(),
                  .obstacles = game.obstacles().liveCount(),
                  .pickups = game.collectibles().liveCount(),
                  .eye = game.camera().position,
                  .seed = game.seed()};
}

// What the meter in the corner submits for `game`: the distance digits, the 'm', the score.
int meterGlyphs(const Game& game) {
    std::array<int, Hud::kMaxDigits> digits{};
    return static_cast<int>(Hud::digitsOf(static_cast<int>(game.distance()), digits)) + 1 +
           static_cast<int>(Hud::digitsOf(game.score(), digits));
}

} // namespace

TEST_CASE("Game starts on the menu with the first run loaded behind it", "[game][assets][states]") {
    fakegl::install();
    Game game = makeMenuGame(7);
    CHECK(game.state() == GameState::Menu);
    CHECK(game.seed() == 7);
    CHECK(game.distance() == 0.0F);
    CHECK(game.runTime() == 0.0F);
    CHECK(game.bestDistance() == 0);
    CHECK_FALSE(game.newBest());
    CHECK_FALSE(game.quitRequested());
    CHECK(game.obstacles().liveCount() > 0); // the run is laid out, only not started
    const Frozen loaded = freeze(game);

    SECTION("nothing runs while the menu is up, whatever the play input") {
        advance(game, 120, Input{.play = {.left = true, .jump = true}});
        advance(game, 120, Input{.play = {.right = true, .pause = true}});
        CHECK(game.state() == GameState::Menu);
        CHECK(freeze(game) == loaded);
        CHECK(game.player().state() == PlayerState::Grounded);
        CHECK_FALSE(game.quitRequested()); // pause is not back
    }
    SECTION("confirm starts that very run, and the press is not its first move") {
        // Space is confirm and jump at once, as main maps it.
        game.update(kDt, Input{.menu = {.confirm = true}, .play = {.right = true, .jump = true}});
        CHECK(game.state() == GameState::Running);
        CHECK(freeze(game) == loaded); // same seed, nothing moved yet
        CHECK(game.player().state() == PlayerState::Grounded);

        game.update(kDt, Input{});
        CHECK(game.distance() > 0.0F);
        CHECK(game.runTime() == kDt);
        CHECK(game.seed() == 7);
    }
    SECTION("back asks to quit and changes nothing else") {
        game.update(kDt, kQ);
        CHECK(game.quitRequested());
        CHECK(game.state() == GameState::Menu);
        CHECK(freeze(game) == loaded);
    }
    SECTION("Escape means nothing on the menu: Q is the way out") {
        advance(game, 10, kEscape);
        CHECK_FALSE(game.quitRequested());
        CHECK(game.state() == GameState::Menu);
        CHECK(freeze(game) == loaded);
    }
    SECTION("confirm wins over back in one step") {
        game.update(kDt, Input{.menu = {.confirm = true, .back = true}});
        CHECK(game.state() == GameState::Running);
        CHECK_FALSE(game.quitRequested());
    }
}

TEST_CASE("Pause freezes the run until confirm or Escape resumes it", "[game][assets][states]") {
    fakegl::install();
    Game game = makeGame(7);
    advance(game, 45, Input{});
    game.update(kDt, Input{.play = {.jump = true}}); // paused in mid-air: the hard case
    advance(game, 5);
    REQUIRE(game.state() == GameState::Running);
    REQUIRE(game.player().state() == PlayerState::Airborne);
    const Frozen running = freeze(game);
    const float verticalSpeed = game.player().verticalSpeed();

    game.update(kDt, kEscape);
    REQUIRE(game.state() == GameState::Paused);
    CHECK(freeze(game) == running); // the step that pauses does not advance

    SECTION("nothing moves, whatever the play input, and the camera is still at any alpha") {
        advance(game, 240, Input{.play = {.left = true, .jump = true}});
        advance(game, 240, Input{.play = {.right = true, .pause = true}});
        CHECK(game.state() == GameState::Paused);
        CHECK(freeze(game) == running);
        CHECK(game.player().verticalSpeed() == verticalSpeed);
        CHECK(game.player().state() == PlayerState::Airborne);
        CHECK(game.camera(0.0F).position == game.camera(1.0F).position);
        CHECK(game.camera(0.5F).target == game.camera(1.0F).target);
    }
    SECTION("confirm resumes where it stopped, and the press is not a move") {
        game.update(kDt, Input{.menu = {.confirm = true}, .play = {.left = true, .jump = true}});
        CHECK(game.state() == GameState::Running);
        CHECK(freeze(game) == running);

        game.update(kDt, Input{});
        CHECK(game.distance() > running.distance);
        CHECK_THAT(game.runTime(),
                   Catch::Matchers::WithinAbs(static_cast<double>(running.runTime + kDt), 1e-6));
        CHECK(game.player().lane() == running.lane);
        CHECK(game.seed() == running.seed);
    }
    SECTION("Escape resumes too: the key that paused the run takes it back") {
        game.update(kDt, kEscape);
        CHECK(game.state() == GameState::Running);
        CHECK(freeze(game) == running); // the step that resumes does not advance either
        CHECK_FALSE(game.quitRequested());

        game.update(kDt, Input{});
        CHECK(game.distance() > running.distance);
        CHECK(game.seed() == running.seed); // the same run, not the menu's next one

        game.update(kDt, kEscape); // and it pauses again: one press, one toggle
        CHECK(game.state() == GameState::Paused);
    }
    SECTION("the run's pause key alone is not enough: the screen reads its own input") {
        // main sets both for Escape. A step that only carried the play half must not resume.
        // One step at a time: a toggle would hide behind an even count of them.
        for (int step = 0; step < 5; ++step) {
            game.update(kDt, Input{.play = {.pause = true}});
            CHECK(game.state() == GameState::Paused);
        }
    }
    SECTION("back asks to quit and changes nothing else; the abandoned run is no record") {
        game.update(kDt, kQ);
        CHECK(game.quitRequested());
        // Not a detour through the menu: the run is where it stopped until main leaves.
        CHECK(game.state() == GameState::Paused);
        CHECK(freeze(game) == running);
        CHECK(game.seed() == running.seed);
        CHECK(game.bestDistance() == 0);
        CHECK_FALSE(game.newBest());
    }
    SECTION("confirm wins over back in one step, as on the menu") {
        game.update(kDt, Input{.menu = {.confirm = true, .back = true}});
        CHECK(game.state() == GameState::Running);
        CHECK_FALSE(game.quitRequested());
    }
    SECTION("endRun ends a paused run too") {
        game.endRun();
        CHECK(game.state() == GameState::GameOver);
        CHECK(game.bestDistance() == static_cast<int>(running.distance));
    }
}

TEST_CASE("One press is one transition: Escape toggles the pause, Q climbs to the menu and out",
          "[game][assets][states]") {
    fakegl::install();
    Game game = makeGame(7);
    advance(game, 30);

    SECTION("two presses from a run: Escape pauses, Q quits") {
        game.update(kDt, kEscape);
        CHECK(game.state() == GameState::Paused);
        CHECK_FALSE(game.quitRequested());
        game.update(kDt, kQ);
        CHECK(game.state() == GameState::Paused);
        CHECK(game.quitRequested());
    }
    SECTION("Q quits from a game over too: no screen leads back to the menu") {
        game.endRun();
        REQUIRE(game.state() == GameState::GameOver);
        game.update(kDt, kQ);
        CHECK(game.state() == GameState::GameOver);
        CHECK(game.quitRequested());
    }
    SECTION("the menu is where the game starts, and Q quits from it") {
        Game fresh = makeMenuGame(7);
        REQUIRE(fresh.state() == GameState::Menu);
        fresh.update(kDt, kQ);
        CHECK(fresh.quitRequested());
    }
    SECTION("Q means nothing in a run: a slip of the finger does not end it") {
        const float before = game.distance();
        advance(game, 10, kQ);
        CHECK(game.state() == GameState::Running);
        CHECK_FALSE(game.quitRequested());
        CHECK(game.distance() > before); // and the run went on
    }
    SECTION("Escape held over two steps toggles twice: paused, then running again") {
        game.update(kDt, kEscape);
        CHECK(game.state() == GameState::Paused);
        game.update(kDt, kEscape);
        CHECK(game.state() == GameState::Running);
        CHECK_FALSE(game.quitRequested());
    }
    SECTION("a slow frame runs six steps on one press and still only pauses") {
        // Main's loop: the pending input goes to the first step and is cleared for the rest.
        Input pending = game::mergeInput(Input{}, kEscape);
        for (int step = 0; step < 6; ++step) {
            game.update(kDt, pending);
            pending = Input{};
        }
        CHECK(game.state() == GameState::Paused);
        CHECK_FALSE(game.quitRequested());
    }
    SECTION("Space on a slow frame resumes once and does not run on into anything else") {
        game.update(kDt, kEscape);
        Input pending = game::mergeInput(Input{}, kConfirm);
        const float before = game.distance();
        for (int step = 0; step < 6; ++step) {
            game.update(kDt, pending);
            pending = Input{};
        }
        CHECK(game.state() == GameState::Running);
        CHECK(game.distance() > before); // five of the six steps ran
    }
    SECTION("Escape in the orbit walk leaves the walk and nothing more") {
        game.update(kDt, Input{.toggleInspect = true});
        REQUIRE(game.inspector().active());
        const float before = game.distance();
        game.update(kDt, kEscape);
        CHECK_FALSE(game.inspector().active());
        CHECK(game.state() == GameState::Running); // not paused: one level up
        CHECK(game.distance() == before);
        CHECK_FALSE(game.quitRequested());

        game.update(kDt, kEscape);
        CHECK(game.state() == GameState::Paused);
    }
    SECTION("Escape in the walk over a pause leaves the walk and does not resume the run") {
        game.update(kDt, kEscape);
        REQUIRE(game.state() == GameState::Paused);
        game.update(kDt, Input{.toggleInspect = true});
        REQUIRE(game.inspector().active());
        game.update(kDt, kEscape); // one level up: out of the walk
        CHECK_FALSE(game.inspector().active());
        CHECK(game.state() == GameState::Paused);
        game.update(kDt, kEscape); // and only the next press resumes
        CHECK(game.state() == GameState::Running);
    }
    SECTION("the orbit walk works over the menu and over a pause, and Space there is no start") {
        game.update(kDt, kEscape);
        REQUIRE(game.state() == GameState::Paused);
        game.update(kDt, Input{.toggleInspect = true});
        CHECK(game.inspector().active());
        advance(game, 10, kConfirm); // Space is the wireframe toggle while inspecting
        advance(game, 10, kQ);       // and Q is nothing there: the walk does not quit the game
        CHECK(game.state() == GameState::Paused);
        CHECK_FALSE(game.quitRequested());
        game.update(kDt, Input{.toggleInspect = true});
        CHECK_FALSE(game.inspector().active());
        CHECK(game.state() == GameState::Paused);
    }
}

TEST_CASE("Game over: confirm retries with the next seed, back asks to quit",
          "[game][assets][states]") {
    fakegl::install();
    Game game = makeGame(7);
    advance(game, 30);
    game.endRun();
    REQUIRE(game.state() == GameState::GameOver);
    const float reached = game.distance();

    SECTION("left, right, jump and pause mean nothing") {
        advance(game, 60, Input{.play = {.left = true, .jump = true, .pause = true}});
        CHECK(game.state() == GameState::GameOver);
        CHECK(game.distance() == reached);
        CHECK(game.seed() == 7);
    }
    SECTION("Escape means nothing either: Q is the way out") {
        advance(game, 10, kEscape);
        CHECK(game.state() == GameState::GameOver);
        CHECK(game.seed() == 7);
        CHECK_FALSE(game.quitRequested());
    }
    SECTION("confirm starts the next seed at once") {
        game.update(kDt, kConfirm);
        CHECK(game.state() == GameState::Running);
        CHECK(game.seed() == 8);
        CHECK(game.distance() == 0.0F);
        CHECK_FALSE(game.newBest());
    }
    SECTION("back asks to quit and changes nothing else; the finished run counts") {
        game.update(kDt, kQ);
        CHECK(game.quitRequested());
        // Not a detour through the menu: the screen stays as it is until main leaves.
        CHECK(game.state() == GameState::GameOver);
        CHECK(game.seed() == 7);
        CHECK(game.distance() == reached);
        CHECK(game.bestDistance() == static_cast<int>(reached));
    }
    SECTION("confirm wins over back in one step") {
        game.update(kDt, Input{.menu = {.confirm = true, .back = true}});
        CHECK(game.state() == GameState::Running);
        CHECK(game.seed() == 8);
        CHECK_FALSE(game.quitRequested());
    }
    SECTION("endRun again is a no-op") {
        const int best = game.bestDistance();
        game.endRun();
        CHECK(game.state() == GameState::GameOver);
        CHECK(game.bestDistance() == best);
    }
}

TEST_CASE("The best distance rises on game over only, in whole metres", "[game][assets][states]") {
    fakegl::install();
    Game game = makeGame(7);
    game.setGhost(true);
    advance(game, 120);
    const int reached = static_cast<int>(game.distance());
    REQUIRE(reached > 5);
    CHECK(game.bestDistance() == 0); // not while the run is on
    CHECK_FALSE(game.newBest());

    SECTION("the first finished run is a new best") {
        game.endRun();
        CHECK(game.bestDistance() == reached);
        CHECK(game.newBest());

        SECTION("a shorter run after it leaves the best and is no record") {
            game.update(kDt, kConfirm);
            CHECK_FALSE(game.newBest()); // cleared by the start
            CHECK(game.bestDistance() == reached);
            advance(game, 30);
            game.endRun();
            CHECK(game.bestDistance() == reached);
            CHECK_FALSE(game.newBest());
        }
        SECTION("a longer run raises it") {
            game.update(kDt, kConfirm);
            advance(game, 240);
            const int farther = static_cast<int>(game.distance());
            REQUIRE(farther > reached);
            game.endRun();
            CHECK(game.bestDistance() == farther);
            CHECK(game.newBest());
        }
        SECTION("the best outlives a retry") {
            game.update(kDt, kConfirm);
            CHECK(game.state() == GameState::Running);
            CHECK(game.bestDistance() == reached);
        }
    }
    SECTION("a run that only equals the best in whole metres is no record") {
        game.setBestDistance(reached);
        game.endRun();
        CHECK(game.bestDistance() == reached);
        CHECK_FALSE(game.newBest());
    }
    SECTION("a best loaded by main is what a run has to beat") {
        game.setBestDistance(reached + 1);
        game.endRun();
        CHECK(game.bestDistance() == reached + 1);
        CHECK_FALSE(game.newBest());
    }
    SECTION("setBestDistance clamps to what the HUD shows") {
        game.setBestDistance(-5);
        CHECK(game.bestDistance() == 0);
        game.setBestDistance(2'000'000'000);
        CHECK(game.bestDistance() == Hud::kMaxValue);
    }
    SECTION("endRun on the menu is a no-op: there is no run to end") {
        Game waiting = makeMenuGame(7);
        waiting.endRun();
        CHECK(waiting.state() == GameState::Menu);
        CHECK(waiting.bestDistance() == 0);
        CHECK_FALSE(waiting.newBest());
    }
}

TEST_CASE("Each state draws its screen over its own background", "[game][assets][states]") {
    namespace screens = game::screens;
    fakegl::install();
    Renderer renderer = makeRenderer();
    Game game = makeMenuGame(7);
    // Two frames: render() names the state's clear color and the next beginFrame clears with it.
    const auto frame = [&] {
        renderer.beginFrame(1280, 720, game.camera());
        game.render(renderer);
        (void)renderer.endFrame();
        renderer.beginFrame(1280, 720, game.camera());
        game.render(renderer);
        return renderer.endFrame();
    };
    // M4.17c: a screen is interface quads, not glyph meshes. Every screen has eight shapes
    // (the panel's two parts, the separator's two, two buttons, two key chips) and one quad per
    // inked character of its text. The run's meter, glyph meshes still, is the run's alone.
    constexpr int kShapes = 8;
    const int menuText = kShapes + inked(screens::kTitleLead) + inked(screens::kTitleTail) +
                         inked(screens::kEdition) + inked(screens::kStart) + inked(screens::kQuit) +
                         inked(screens::kConfirmKey) + inked(screens::kBackKey);
    const int keys = inked(screens::kConfirmKey) + inked(screens::kBackKey);
    const auto numbers = [&](int meters, int coins) {
        std::array<char, screens::kMaxNumberText> buffer{};
        return inked(screens::kDistanceLabel) + inked(screens::metersText(buffer, meters)) +
               inked(screens::kCoinsLabel) + inked(screens::groupedNumber(buffer, coins));
    };
    const auto pauseText = [&](int meters, int coins) {
        return kShapes + inked(screens::kPaused) + numbers(meters, coins) +
               inked(screens::kResume) + inked(screens::kQuit) + keys;
    };
    const auto overText = [&](int meters, int coins) {
        return kShapes + inked(screens::kGameOver) + numbers(meters, coins) +
               inked(screens::kRetry) + inked(screens::kQuit) + keys;
    };

    SECTION("menu: the title and the buttons, no meter, the best once there is one") {
        const FrameStats first = frame();
        CHECK(first.hudElements == 0);
        CHECK(first.uiQuads == menuText);
        CHECK(first.submitted > 9); // the loaded run is the backdrop
        CHECK(g.lastClearColor == g.lastSkyHorizon);
        CHECK(g.lastFogColor == g.lastSkyHorizon);

        game.setBestDistance(1234);
        const FrameStats best = frame();
        CHECK(best.uiQuads == menuText + inked(screens::kBestLabel) + inked("1,234 m"));
        CHECK(best.hudElements == 0);
    }
    SECTION("running: the meter alone, and no quad of the interface") {
        game.update(kDt, kConfirm);
        const FrameStats stats = frame();
        CHECK(stats.hudElements == meterGlyphs(game));
        CHECK(stats.uiQuads == 0);
        CHECK(g.lastClearColor == game::skyAt(game.timeOfDay()).colors.horizon);
    }
    SECTION("paused: the pause screen with the run's numbers, and the meter gone") {
        game.update(kDt, kConfirm);
        advance(game, 120); // 2 s: 16 m, still on the obstacle-free start
        game.update(kDt, kEscape);
        REQUIRE(game.state() == GameState::Paused);
        // Two digits of distance and one of coins: a screen that showed either number in the
        // other's place would draw a different count of quads.
        REQUIRE(static_cast<int>(game.distance()) >= 10);
        REQUIRE(game.score() < 10);
        const FrameStats stats = frame();
        CHECK(stats.hudElements == 0); // the panel shows the same numbers
        CHECK(stats.uiQuads == pauseText(static_cast<int>(game.distance()), game.score()));
        CHECK(g.lastClearColor == g.lastSkyHorizon);
    }
    SECTION("game over with a record: the distance, the coins and NEW BEST") {
        game.update(kDt, kConfirm);
        advance(game, 30);
        game.endRun();
        REQUIRE(game.newBest());
        const FrameStats stats = frame();
        CHECK(stats.hudElements == 0);
        CHECK(stats.uiQuads ==
              overText(static_cast<int>(game.distance()), game.score()) + inked(screens::kNewBest));
        CHECK(g.lastClearColor == g.lastSkyHorizon);
    }
    SECTION("game over without one: the distance, the coins and the best to beat") {
        game.setBestDistance(5000);
        game.update(kDt, kConfirm);
        advance(game, 30);
        game.endRun();
        REQUIRE_FALSE(game.newBest());
        const FrameStats stats = frame();
        CHECK(stats.hudElements == 0);
        CHECK(stats.uiQuads == overText(static_cast<int>(game.distance()), game.score()) +
                                   inked(screens::kBestPrefix) + inked("5,000 m"));
    }
    SECTION("the orbit walk hides the screen and keeps the meter") {
        game.update(kDt, kConfirm);
        advance(game, 30);
        game.update(kDt, kEscape);
        game.update(kDt, Input{.toggleInspect = true});
        REQUIRE(game.inspector().active());
        const FrameStats stats = frame();
        CHECK(stats.hudElements == meterGlyphs(game));
        CHECK(stats.uiQuads == 0);
        // The walk sees the sky as the run does.
        CHECK(g.lastSkyHorizon == game::skyAt(game.timeOfDay()).colors.horizon);
    }
    SECTION("no screen dims the daylight: every state uploads the run's zone values") {
        // M4.6b: the post pass darkens the picture. Every slot's zone carries its daylight
        // level and nothing else: z of the uploaded triple.
        const auto zonesAreTheDaylight = [&] {
            (void)frame();
            REQUIRE(g.brightnessZoneUpload == game::Track::kChunkCount);
            for (std::size_t i = 0; i < g.brightnessZoneUpload; ++i) {
                const math::Vec3 zone = g.brightnessZones[i];
                const game::PlacedChunk* slot = game.track().chunkAt(zone.x);
                REQUIRE(slot != nullptr);
                const float level = game::daylightLevel(slot->prefab->daylightFactor,
                                                        lightAt(game, shippedTuning().light));
                if (zone.z != level) {
                    return false;
                }
            }
            return true;
        };
        CHECK(zonesAreTheDaylight()); // menu
        game.update(kDt, kConfirm);
        CHECK(zonesAreTheDaylight()); // running
        advance(game, 30);
        game.update(kDt, kEscape);
        CHECK(zonesAreTheDaylight()); // paused
        game.update(kDt, Input{.toggleInspect = true});
        CHECK(zonesAreTheDaylight()); // the orbit walk
        game.update(kDt, Input{.toggleInspect = true});
        game.endRun();
        CHECK(zonesAreTheDaylight()); // game over
    }
    SECTION("no state's frame allocates in the game") {
        const auto renderAllocations = [&] {
            renderer.beginFrame(1280, 720, game.camera());
            const std::size_t before = g_allocations;
            game.render(renderer);
            const std::size_t allocations = g_allocations - before;
            (void)renderer.endFrame();
            return allocations;
        };
        (void)frame(); // the first frame may grow the draw lists
        game.setBestDistance(77);
        CHECK(renderAllocations() == 0); // menu
        game.update(kDt, kConfirm);
        advance(game, 30);
        game.update(kDt, kEscape);
        CHECK(renderAllocations() == 0); // paused
        game.endRun();
        CHECK(renderAllocations() == 0); // game over
    }
}

// ------------------------------------------------------------------ M4.10b: the day's clock
TEST_CASE("The time of day starts with the run and moves only while it runs",
          "[game][assets][sky]") {
    fakegl::install();
    const game::SkyTuning sky = shippedTuning().sky;
    REQUIRE(sky.dayLength > 0.0F);
    Game game = makeMenuGame(7);
    game.setGhost(true);
    CHECK(game.timeOfDay() == sky.startTime);

    SECTION("the menu holds the clock at the start time") {
        advance(game, 240);
        CHECK(game.timeOfDay() == sky.startTime);
    }
    SECTION("a run advances it by dt over the day length, step by step") {
        game.update(kDt, kConfirm);
        CHECK(game.timeOfDay() == sky.startTime); // the step that starts does not run
        advance(game, 600);                       // ten seconds
        CHECK_THAT(game.timeOfDay(),
                   Catch::Matchers::WithinAbs(
                       static_cast<double>(sky.startTime + (10.0F / sky.dayLength)), 1e-4));
        CHECK_THAT(
            game.timeOfDay(),
            Catch::Matchers::WithinAbs(
                static_cast<double>(sky.startTime + (game.runTime() / sky.dayLength)), 1e-4));
    }
    SECTION("pause, the orbit walk and game over all stop it") {
        game.update(kDt, kConfirm);
        advance(game, 120);
        const float reached = game.timeOfDay();
        REQUIRE(reached > sky.startTime);

        game.update(kDt, kEscape);
        advance(game, 120);
        CHECK(game.timeOfDay() == reached);
        game.update(kDt, kConfirm);
        game.update(kDt, Input{.toggleInspect = true});
        const float inspecting = game.timeOfDay();
        advance(game, 120);
        CHECK(game.timeOfDay() == inspecting);
        game.update(kDt, Input{.toggleInspect = true});
        game.endRun();
        const float over = game.timeOfDay();
        advance(game, 120);
        CHECK(game.timeOfDay() == over);
    }
    SECTION("every new run starts the day again: retry, restart() and the menu") {
        game.update(kDt, kConfirm);
        advance(game, 300);
        REQUIRE(game.timeOfDay() > sky.startTime);
        game.endRun();
        game.update(kDt, kConfirm);
        CHECK(game.timeOfDay() == sky.startTime);

        advance(game, 300);
        game.restart();
        CHECK(game.timeOfDay() == sky.startTime);
    }
    SECTION("applyTuning: the day length from the next step, the start time from the next run") {
        game.update(kDt, kConfirm);
        game::GameTuning tuning = shippedTuning();
        tuning.sky = game::SkyTuning{.dayLength = 2.0F, .startTime = 0.9F};
        game.applyTuning(tuning);
        CHECK(game.timeOfDay() == sky.startTime); // the run under way keeps its clock...
        advance(game, 60);                        // ...and runs it at the new pace: half a day
        float expected = sky.startTime + 0.5F;
        expected -= std::floor(expected);
        CHECK_THAT(game.timeOfDay(),
                   Catch::Matchers::WithinAbs(static_cast<double>(expected), 1e-3));
        game.restart();
        CHECK(game.timeOfDay() == 0.9F);
    }
    SECTION("the clock wraps at midnight and never leaves [0, 1)") {
        game::GameTuning tuning = shippedTuning();
        tuning.sky = game::SkyTuning{.dayLength = 1.5F, .startTime = 0.95F};
        game.applyTuning(tuning);
        game.restart();
        float previous = game.timeOfDay();
        int wraps = 0;
        for (int i = 0; i < 600; ++i) { // ten seconds: more than six days
            game.update(kDt, Input{});
            const float now = game.timeOfDay();
            REQUIRE(now >= 0.0F);
            REQUIRE(now < 1.0F);
            wraps += now < previous ? 1 : 0;
            previous = now;
        }
        CHECK(wraps >= 6);
        CHECK(wraps <= 7);
    }
    SECTION("a day length of 0 stops the clock") {
        game::GameTuning tuning = shippedTuning();
        tuning.sky = game::SkyTuning{.dayLength = 0.0F, .startTime = 0.6F};
        game.applyTuning(tuning);
        game.restart();
        advance(game, 600);
        CHECK(game.timeOfDay() == 0.6F);
        CHECK(game.distance() > 50.0F); // the run itself went on
    }
}

TEST_CASE("The sky, the fog and the daylight move together through a day", "[game][assets][sky]") {
    fakegl::install();
    Renderer renderer = makeRenderer();
    game::GameTuning tuning = shippedTuning();
    tuning.sky = game::SkyTuning{.dayLength = 12.0F, .startTime = 0.0F}; // a day in 12 s
    Game game = makeGame(7, tuning);
    game.setGhost(true);

    float darkestOpenSky = 1.0F;
    float brightestOpenSky = 0.0F;
    std::set<int> quarters;
    for (int tenth = 0; tenth < 120; ++tenth) { // one whole day, sampled ten times a second
        advance(game, 6);
        renderer.beginFrame(1280, 720, game.camera());
        game.render(renderer);
        (void)renderer.endFrame();

        const game::SkyState sky = game::skyAt(game.timeOfDay());
        INFO("time of day " << game.timeOfDay());
        // One function call, three consumers: the sky pass, the fog, the zones.
        REQUIRE(g.lastSkyZenith == sky.colors.zenith);
        REQUIRE(g.lastSkyHorizon == sky.colors.horizon);
        REQUIRE(g.lastSkyGround == sky.colors.ground);
        REQUIRE(g.lastFogColor == sky.colors.horizon);

        const game::LightTuning now = lightAt(game, tuning.light);
        REQUIRE(now.outside == tuning.light.outside * sky.outside);
        for (std::size_t i = 0; i < g.brightnessZoneUpload; ++i) {
            const game::PlacedChunk* slot = game.track().chunkAt(g.brightnessZones[i].x);
            REQUIRE(slot != nullptr);
            REQUIRE(g.brightnessZones[i].z ==
                    game::daylightLevel(slot->prefab->daylightFactor, now));
            if (slot->prefab->daylightFactor == 1.0F) { // open sky: the outside level itself
                darkestOpenSky = std::min(darkestOpenSky, g.brightnessZones[i].z);
                brightestOpenSky = std::max(brightestOpenSky, g.brightnessZones[i].z);
            }
        }
        quarters.insert(static_cast<int>(game.timeOfDay() * 4.0F));
    }
    CHECK(quarters == std::set<int>{0, 1, 2, 3}); // night, morning, afternoon, evening
    // Open sky was seen near its darkest and near its brightest: the scene's light did move.
    CHECK(darkestOpenSky < 0.4F);
    CHECK(brightestOpenSky > 0.9F);
    CHECK(darkestOpenSky >= tuning.light.floor);
}
