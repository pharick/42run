// M2.1: game::Game skeleton. State machine and run time are pure logic; create() and render()
// go through a fake GL table (Mesh upload, Renderer draw calls) with the real assets/ copy.

#include "engine/camera.hpp"
#include "engine/frame_timer.hpp"
#include "engine/gl/gl.hpp"
#include "engine/math/mat4.hpp"
#include "engine/math/vec.hpp"
#include "engine/renderer.hpp"
#include "game/chunk.hpp"
#include "game/difficulty.hpp"
#include "game/game.hpp"
#include "platform/fs/fs.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <new>
#include <optional>
#include <set>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

// ------------------------------------------------------------------ allocation counter
// Replacing the global allocation functions counts every heap allocation this executable
// makes, which is how "no per-frame allocation" is checked rather than assumed.
// MSVC declares these with reserved parameter names (_Block, _Size), which cannot be repeated here.
// NOLINTBEGIN(readability-inconsistent-declaration-parameter-name)
// NOLINTBEGIN(cppcoreguidelines-no-malloc)
// NOLINTBEGIN(cppcoreguidelines-owning-memory)
// NOLINTBEGIN(cppcoreguidelines-avoid-non-const-global-variables)
// NOLINTBEGIN(misc-use-anonymous-namespace)
// NOLINTBEGIN(readability-redundant-declaration)
std::size_t g_allocations = 0;

void* operator new(std::size_t size) {
    ++g_allocations;
    if (void* p = std::malloc(size == 0 ? 1 : size)) {
        return p;
    }
    throw std::bad_alloc{};
}
void* operator new[](std::size_t size) {
    return operator new(size);
}
void operator delete(void* p) noexcept {
    std::free(p);
}
void operator delete[](void* p) noexcept {
    std::free(p);
}
void operator delete(void* p, std::size_t /*size*/) noexcept {
    std::free(p);
}
void operator delete[](void* p, std::size_t /*size*/) noexcept {
    std::free(p);
}
// NOLINTEND(readability-redundant-declaration)
// NOLINTEND(misc-use-anonymous-namespace)
// NOLINTEND(cppcoreguidelines-avoid-non-const-global-variables)
// NOLINTEND(cppcoreguidelines-owning-memory)
// NOLINTEND(cppcoreguidelines-no-malloc)
// NOLINTEND(readability-inconsistent-declaration-parameter-name)

namespace fs = std::filesystem;
using engine::FrameStats;
using engine::Renderer;
using game::Game;
using game::GameState;
using game::Input;

namespace {

// ------------------------------------------------------------------ fake GL
// The minimum for ShaderProgram::load, Texture, Mesh and Renderer::endFrame to run: ids are
// handed out, compile and link succeed, uniforms resolve, draws are counted.
struct FakeGl {
    GLuint nextId{1};
    GLuint boundVao{0};
    std::set<GLuint> liveVaos;
    int drawCalls{0};
    int vaoBinds{0};                       // non-zero binds
    std::vector<math::Mat4> modelMatrices; // every uModelMatrix upload, in draw order
    math::Vec3 lastClearColor;             // what the last beginFrame cleared to
    std::vector<GLuint> drawVaos;          // the VAO bound at each DrawElements
};

constexpr GLint kLocModel = 3; // the location the fake hands out for uModelMatrix

// Test fixture, reset by installFakeGl(). Two suppressions, one per line, so clang-format
// cannot wrap a marker away from the declaration it applies to.
// NOLINTBEGIN(cppcoreguidelines-avoid-non-const-global-variables)
// NOLINTBEGIN(bugprone-throwing-static-initialization)
FakeGl g;
// NOLINTEND(bugprone-throwing-static-initialization)
// NOLINTEND(cppcoreguidelines-avoid-non-const-global-variables)

GLuint APIENTRY fakeCreate(GLenum /*type*/) {
    return g.nextId++;
}
GLuint APIENTRY fakeCreateProgram() {
    return g.nextId++;
}
void APIENTRY fakeGenIds(GLsizei n, GLuint* ids) {
    for (GLsizei i = 0; i < n; ++i) {
        ids[i] = g.nextId++;
    }
}
void APIENTRY fakeGenVertexArrays(GLsizei n, GLuint* ids) {
    fakeGenIds(n, ids);
    for (GLsizei i = 0; i < n; ++i) {
        g.liveVaos.insert(ids[i]);
    }
}
void APIENTRY fakeDeleteVertexArrays(GLsizei n, const GLuint* ids) {
    for (GLsizei i = 0; i < n; ++i) {
        g.liveVaos.erase(ids[i]);
    }
}
void APIENTRY fakeDeleteIds(GLsizei /*n*/, const GLuint* /*ids*/) {}
void APIENTRY fakeShaderSource(GLuint /*s*/, GLsizei /*n*/, const GLchar* const* /*src*/,
                               const GLint* /*len*/) {}
void APIENTRY fakeNoArgUint(GLuint /*id*/) {}
void APIENTRY fakeTwoUint(GLuint /*a*/, GLuint /*b*/) {}
void APIENTRY fakeStatusOk(GLuint /*id*/, GLenum pname, GLint* params) {
    *params = (pname == GL_COMPILE_STATUS || pname == GL_LINK_STATUS) ? GL_TRUE : 0;
}
void APIENTRY fakeInfoLog(GLuint /*id*/, GLsizei bufSize, GLsizei* length, GLchar* log) {
    if (bufSize > 0) {
        log[0] = '\0';
    }
    if (length != nullptr) {
        *length = 0;
    }
}
GLint APIENTRY fakeGetUniformLocation(GLuint /*program*/, const GLchar* name) {
    return std::strcmp(name, "uModelMatrix") == 0 ? kLocModel : 0;
}
void APIENTRY fakeUniform1i(GLint /*loc*/, GLint /*v*/) {}
void APIENTRY fakeUniform1f(GLint /*loc*/, GLfloat /*v*/) {}
void APIENTRY fakeUniform3f(GLint /*loc*/, GLfloat /*a*/, GLfloat /*b*/, GLfloat /*c*/) {}
void APIENTRY fakeUniformMatrix4fv(GLint loc, GLsizei /*n*/, GLboolean /*t*/, const GLfloat* v) {
    if (loc == kLocModel) {
        math::Mat4 m;
        std::copy_n(v, m.m.size(), m.m.begin());
        g.modelMatrices.push_back(m);
    }
}
void APIENTRY fakeActiveTexture(GLenum /*unit*/) {}
void APIENTRY fakeBindTexture(GLenum /*target*/, GLuint /*id*/) {}
void APIENTRY fakePixelStorei(GLenum /*pname*/, GLint /*param*/) {}
void APIENTRY fakeTexImage2D(GLenum /*t*/, GLint /*l*/, GLint /*f*/, GLsizei /*w*/, GLsizei /*h*/,
                             GLint /*b*/, GLenum /*fmt*/, GLenum /*type*/, const void* /*px*/) {}
void APIENTRY fakeTexParameteri(GLenum /*t*/, GLenum /*p*/, GLint /*v*/) {}
void APIENTRY fakeBindVertexArray(GLuint vao) {
    g.boundVao = vao;
    if (vao != 0) {
        ++g.vaoBinds;
    }
}
void APIENTRY fakeBindBuffer(GLenum /*target*/, GLuint /*id*/) {}
void APIENTRY fakeBufferData(GLenum /*t*/, GLsizeiptr /*size*/, const void* /*d*/, GLenum /*u*/) {}
void APIENTRY fakeVertexAttribPointer(GLuint /*i*/, GLint /*s*/, GLenum /*t*/, GLboolean /*n*/,
                                      GLsizei /*stride*/, const void* /*p*/) {}
void APIENTRY fakeEnableVertexAttribArray(GLuint /*i*/) {}
void APIENTRY fakeDrawElements(GLenum /*mode*/, GLsizei /*count*/, GLenum /*type*/,
                               const void* /*indices*/) {
    ++g.drawCalls;
    g.drawVaos.push_back(g.boundVao);
}
void APIENTRY fakeViewport(GLint /*x*/, GLint /*y*/, GLsizei /*w*/, GLsizei /*h*/) {}
void APIENTRY fakeClearColor(GLfloat r, GLfloat gg, GLfloat b, GLfloat /*a*/) {
    g.lastClearColor = math::Vec3(r, gg, b);
}
void APIENTRY fakeClear(GLbitfield /*mask*/) {}
void APIENTRY fakeEnable(GLenum /*cap*/) {}
void APIENTRY fakeDisable(GLenum /*cap*/) {}
void APIENTRY fakePolygonMode(GLenum /*face*/, GLenum /*mode*/) {}
GLenum APIENTRY fakeGetError() {
    return GL_NO_ERROR;
}

void installFakeGl() {
    g = FakeGl{};
    gl::CreateShader = &fakeCreate;
    gl::ShaderSource = &fakeShaderSource;
    gl::CompileShader = &fakeNoArgUint;
    gl::GetShaderiv = &fakeStatusOk;
    gl::GetShaderInfoLog = &fakeInfoLog;
    gl::DeleteShader = &fakeNoArgUint;
    gl::CreateProgram = &fakeCreateProgram;
    gl::AttachShader = &fakeTwoUint;
    gl::DetachShader = &fakeTwoUint;
    gl::LinkProgram = &fakeNoArgUint;
    gl::GetProgramiv = &fakeStatusOk;
    gl::GetProgramInfoLog = &fakeInfoLog;
    gl::UseProgram = &fakeNoArgUint;
    gl::DeleteProgram = &fakeNoArgUint;
    gl::GetUniformLocation = &fakeGetUniformLocation;
    gl::Uniform1i = &fakeUniform1i;
    gl::Uniform1f = &fakeUniform1f;
    gl::Uniform3f = &fakeUniform3f;
    gl::UniformMatrix4fv = &fakeUniformMatrix4fv;
    gl::GenTextures = &fakeGenIds;
    gl::DeleteTextures = &fakeDeleteIds;
    gl::ActiveTexture = &fakeActiveTexture;
    gl::BindTexture = &fakeBindTexture;
    gl::PixelStorei = &fakePixelStorei;
    gl::TexImage2D = &fakeTexImage2D;
    gl::TexParameteri = &fakeTexParameteri;
    gl::GenVertexArrays = &fakeGenVertexArrays;
    gl::BindVertexArray = &fakeBindVertexArray;
    gl::GenBuffers = &fakeGenIds;
    gl::BindBuffer = &fakeBindBuffer;
    gl::BufferData = &fakeBufferData;
    gl::VertexAttribPointer = &fakeVertexAttribPointer;
    gl::EnableVertexAttribArray = &fakeEnableVertexAttribArray;
    gl::DrawElements = &fakeDrawElements;
    gl::DeleteBuffers = &fakeDeleteIds;
    gl::DeleteVertexArrays = &fakeDeleteVertexArrays;
    gl::Viewport = &fakeViewport;
    gl::ClearColor = &fakeClearColor;
    gl::Clear = &fakeClear;
    gl::Enable = &fakeEnable;
    gl::Disable = &fakeDisable;
    gl::PolygonMode = &fakePolygonMode;
    gl::GetError = &fakeGetError;
}

// ------------------------------------------------------------------ helpers
constexpr float kDt = 1.0F / 60.0F;

// Game and Renderer are move-only without default constructors, so no value_or: abort on the
// failure path instead of leaving an unchecked optional access for clang-tidy to flag.
Game makeGame() {
    std::optional<Game> game = Game::create(platform::fs::assetRoot());
    if (!game) {
        std::abort();
    }
    return std::move(*game);
}

Game makeGame(std::uint32_t seed) {
    std::optional<Game> game = Game::create(platform::fs::assetRoot(), seed);
    if (!game) {
        std::abort();
    }
    return std::move(*game);
}

Renderer makeRenderer() {
    std::optional<Renderer> renderer = Renderer::create(platform::fs::assetRoot());
    if (!renderer) {
        std::abort();
    }
    return std::move(*renderer);
}

void advance(Game& game, int frames, const Input& input = Input{}) {
    for (int i = 0; i < frames; ++i) {
        game.update(kDt, input);
    }
}

} // namespace

// ------------------------------------------------------------------ type contract
static_assert(!std::is_copy_constructible_v<Game>);
static_assert(std::is_nothrow_move_constructible_v<Game>);
static_assert(std::is_nothrow_move_assignable_v<Game>);
static_assert(std::is_trivially_copyable_v<Input>);

// ------------------------------------------------------------------ create
TEST_CASE("Game::create loads the placeholder scene", "[game][assets]") {
    installFakeGl();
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
    installFakeGl();
    Game game = makeGame();

    SECTION("accumulates dt frame by frame") {
        advance(game, 3);
        CHECK_THAT(game.runTime(), Catch::Matchers::WithinAbs(3.0 / 60.0, 1e-6));
        advance(game, 57);
        CHECK_THAT(game.runTime(), Catch::Matchers::WithinAbs(1.0, 1e-5));
        CHECK(game.state() == GameState::Running);
    }
    SECTION("lane and jump inputs do not change the state yet (M2.2)") {
        advance(game, 10, Input{.left = true, .right = true, .jump = true});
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
    installFakeGl();
    Game game = makeGame();
    advance(game, 30);
    const float midRun = game.runTime();
    REQUIRE(midRun > 0.0F);

    SECTION("a stray restart press mid-run is ignored") {
        game.update(kDt, Input{.restart = true});
        CHECK(game.state() == GameState::Running);
        CHECK_THAT(game.runTime(),
                   Catch::Matchers::WithinAbs(static_cast<double>(midRun + kDt), 1e-6));
    }
    SECTION("restart input in game over starts a fresh run") {
        game.endRun();
        advance(game, 10); // sitting on the game-over screen
        game.update(kDt, Input{.restart = true});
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
    installFakeGl();
    Renderer renderer = makeRenderer();
    Game game = makeGame();
    advance(game, 10);
    const float before = game.runTime();

    const Game& constGame = game; // render is const: it must compile on a const reference
    renderer.beginFrame(1280, 720, constGame.camera());
    constGame.render(renderer);
    const FrameStats stats = renderer.endFrame();

    // M2.3 scene: the checkered track (two tile meshes) plus the player box -> three VAO runs.
    CHECK(stats.submitted >= 2);
    CHECK(stats.hudElements == 2); // "0 m"
    CHECK(stats.drawCalls == stats.submitted + stats.hudElements);
    CHECK(stats.vaoBinds == 3 + 2); // + the two HUD glyph meshes
    CHECK(g.drawCalls == stats.drawCalls);
    CHECK(game.runTime() == before);
    CHECK(game.state() == GameState::Running);

    SECTION(
        "exactly one draw is the player box: at the player's position, scaled to 0.5 x 1.7 x 0.4") {
        // The box mesh is 0.6 x 0.606 x 0.62 with a bottom-centre pivot, so the model matrix is
        // translate(player) * scale(0.5/0.6, 1.7/0.606, 0.4/0.62): the translation column holds
        // the player's position and the axis columns the scale factors.
        const math::Vec3 pos = game.player().position();
        int playerBoxes = 0;
        for (const math::Mat4& m : g.modelMatrices) {
            const bool scaled = std::fabs(m.at(0, 0) - (0.5F / 0.6F)) < 1e-4F &&
                                std::fabs(m.at(1, 1) - (1.7F / 0.606F)) < 1e-4F &&
                                std::fabs(m.at(2, 2) - (0.4F / 0.62F)) < 1e-4F;
            if (!scaled) {
                continue;
            }
            ++playerBoxes;
            CHECK_THAT(m.at(0, 3), Catch::Matchers::WithinAbs(static_cast<double>(pos.x), 1e-5));
            CHECK_THAT(m.at(1, 3), Catch::Matchers::WithinAbs(static_cast<double>(pos.y), 1e-5));
            CHECK_THAT(m.at(2, 3), Catch::Matchers::WithinAbs(static_cast<double>(pos.z), 1e-5));
        }
        CHECK(playerBoxes == 1);
    }
    SECTION("the box follows the player into the right lane and up into a jump") {
        game.update(kDt, Input{.right = true, .jump = true});
        advance(game, 10);
        REQUIRE(game.player().x() > 0.1F);
        REQUIRE(game.player().y() > 0.1F);
        g.modelMatrices.clear();
        g.drawVaos.clear();
        renderer.beginFrame(1280, 720, game.camera());
        game.render(renderer);
        (void)renderer.endFrame();
        const math::Vec3 pos = game.player().position();
        const auto it = std::ranges::find_if(g.modelMatrices, [&](const math::Mat4& m) {
            return std::fabs(m.at(0, 3) - pos.x) < 1e-5F && std::fabs(m.at(1, 3) - pos.y) < 1e-5F;
        });
        CHECK(it != g.modelMatrices.end());
    }
    SECTION("the same again on the game-over screen") {
        game.endRun();
        renderer.beginFrame(1280, 720, game.camera());
        game.render(renderer);
        CHECK(renderer.endFrame().submitted == stats.submitted);
    }
}

TEST_CASE("Game::camera is the runner camera from PLAN.md", "[game][assets]") {
    installFakeGl();
    Game game = makeGame();
    advance(game, 1); // the camera is placed in update

    // (0, 2.5, z + 3) looking at (0, 1.1, z - 8): behind and above, down the track, and it does
    // not sway with the player's x.
    const auto expectCamera = [&](float z) {
        const engine::Camera& cam = game.camera();
        CHECK_THAT(cam.position.x, Catch::Matchers::WithinAbs(0.0, 1e-5));
        CHECK_THAT(cam.position.y, Catch::Matchers::WithinAbs(2.5, 1e-5));
        CHECK_THAT(cam.position.z, Catch::Matchers::WithinAbs(static_cast<double>(z) + 3.0, 1e-4));
        CHECK_THAT(cam.target.x, Catch::Matchers::WithinAbs(0.0, 1e-5));
        CHECK_THAT(cam.target.y, Catch::Matchers::WithinAbs(1.1, 1e-5));
        CHECK_THAT(cam.target.z, Catch::Matchers::WithinAbs(static_cast<double>(z) - 8.0, 1e-4));
        CHECK(cam.up == math::Vec3(0.0F, 1.0F, 0.0F));
        // The player stands in front of the camera (view-space -Z).
        const math::Vec3 playerInView = math::transformPoint(cam.view(), game.player().position());
        CHECK(playerInView.z < 0.0F);
    };

    SECTION("at the start of a run") {
        expectCamera(game.player().position().z);
    }
    SECTION("stays centred while the player is in the right lane") {
        game.update(kDt, Input{.right = true});
        advance(game, 120);
        REQUIRE(game.player().lane() == 1);
        expectCamera(game.player().position().z);
    }
    SECTION("freezes on game over") {
        game.endRun();
        const engine::Camera frozen = game.camera();
        advance(game, 30, Input{.left = true, .jump = true});
        CHECK(game.camera().position == frozen.position);
        CHECK(game.camera().target == frozen.target);
    }
}

// ------------------------------------------------------------------ M2.3: the track
TEST_CASE("Game runs the player down the track at the curve's speed and keeps the floor under it",
          "[game][assets]") {
    installFakeGl();
    Game game = makeGame();
    const game::Difficulty curve{};
    STATIC_CHECK(game::Difficulty{}.baseSpeed > 0.0F);

    advance(game, 120); // two seconds at 60 Hz: at least 2 * base, a little more as speed rises
    CHECK(game.player().z() <= -2.0F * curve.baseSpeed);
    CHECK(game.player().z() > -2.0F * curve.maxSpeed);
    CHECK(game.track().covers(game.player().z()));
    CHECK(game.track().covers(game.player().z() + 3.0F));
    // The camera moved with the player.
    CHECK_THAT(game.camera().position.z,
               Catch::Matchers::WithinAbs(static_cast<double>(game.player().z()) + 3.0, 1e-4));

    SECTION("game over stops the run; restart starts over on a fresh track") {
        game.endRun();
        const float frozenZ = game.player().z();
        advance(game, 60);
        CHECK(game.player().z() == frozenZ);

        game.update(kDt, Input{.restart = true});
        CHECK(game.player().z() <= 0.0F);
        CHECK(game.player().z() > -1.0F);
        CHECK(game.track().backZ() == 0.0F);
        CHECK(game.track().covers(0.0F));
    }
}

TEST_CASE("A steady-state frame allocates nothing", "[game][assets]") {
    installFakeGl();
    Renderer renderer = makeRenderer();
    Game game = makeGame();

    const auto frame = [&] {
        g.modelMatrices.clear();
        g.drawVaos.clear(); // the fixture's own recording must not grow either
        game.update(kDt, Input{});
        renderer.beginFrame(1280, 720, game.camera());
        game.render(renderer);
        (void)renderer.endFrame();
    };

    // Warm up: first-frame growth of the draw list and the uniform-location cache is allowed.
    frame();
    frame();

    // 600 frames = 10 s: about 80 m of track, several chunk recycles, lane changes and jumps.
    const std::size_t before = g_allocations;
    for (int i = 0; i < 600; ++i) {
        const Input input{.left = i % 97 == 0, .right = i % 61 == 0, .jump = i % 45 == 0};
        g.modelMatrices.clear();
        g.drawVaos.clear();
        game.update(kDt, input);
        renderer.beginFrame(1280, 720, game.camera());
        game.render(renderer);
        (void)renderer.endFrame();
    }
    const std::size_t allocations = g_allocations - before;
    CHECK(allocations == 0);
}

// ------------------------------------------------------------------ M2.5: generator in the game
TEST_CASE("Game fills the track from the cube pool and reseeds on restart", "[game][assets]") {
    installFakeGl();

    SECTION("every slot carries a chunk tagged cube") {
        const Game game = makeGame();
        for (const game::Chunk& c : game.track().chunks()) {
            REQUIRE(c.data != nullptr);
            CHECK(c.data->hasTag("cube"));
        }
        // The first two chunks (behind and under the player) are obstacle-free start chunks.
        std::vector<const game::Chunk*> slots;
        for (const game::Chunk& c : game.track().chunks()) {
            slots.push_back(&c);
        }
        std::ranges::sort(slots, [](const game::Chunk* a, const game::Chunk* b) {
            return a->zStart > b->zStart;
        });
        CHECK(slots[0]->data->hasTag("start"));
        CHECK(slots[1]->data->hasTag("start"));
    }
    SECTION("the same seed gives the same track, a different seed a different one") {
        const auto names = [](const Game& which) {
            std::vector<std::string> out;
            for (const game::Chunk& c : which.track().chunks()) {
                out.push_back(c.data->name);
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
        for (const game::Chunk& ch : a.track().chunks()) {
            CHECK(ch.data != nullptr); // recycled slots got data from the generator
        }
        // 4321 differs somewhere in the first 300 m (three cube chunks, 30+ picks).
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
        game.update(kDt, Input{.restart = true});
        // Run k of a session uses seed + k: a pure function of the first seed, independent of
        // how far the previous run got, so a whole session replays from one number.
        CHECK(game.seed() == first + 1);
        CHECK(game.track().backZ() == 0.0F);
        for (const game::Chunk& ch : game.track().chunks()) {
            CHECK(ch.data != nullptr);
        }
        // Deterministic: a second game from the same first seed restarts to the same second seed
        // even though it never ran, and lays out the same track.
        Game twin = makeGame(first);
        twin.endRun();
        twin.update(kDt, Input{.restart = true});
        CHECK(twin.seed() == game.seed());
        for (std::size_t i = 0; i < game.track().chunks().size(); ++i) {
            const game::ChunkData* mine = game.track().chunks()[i].data;
            const game::ChunkData* theirs = twin.track().chunks()[i].data;
            REQUIRE(mine != nullptr);
            REQUIRE(theirs != nullptr);
            CHECK(theirs->name == mine->name);
        }
    }
}

// ------------------------------------------------------------------ M2.6: collision in the game
TEST_CASE("Running straight ends the run on the first cube in the lane", "[game][assets]") {
    installFakeGl();
    // Every non-empty cube chunk blocks lane 0 at ground level (a slalom cube or the low bar),
    // and only the first two chunks of a run are empty, so a passive run must end within the
    // first few chunks for any seed.
    for (const std::uint32_t seed : {1U, 7U, 1234U, 99999U}) {
        Game game = makeGame(seed);
        INFO("seed " << seed);
        int frames = 0;
        while (game.state() == GameState::Running && frames < 60 * 60) {
            game.update(kDt, Input{});
            ++frames;
        }
        CHECK(game.state() == GameState::GameOver);
        // Past the two start chunks (24 m) but not absurdly far.
        CHECK(game.player().z() < -24.0F);
        CHECK(game.player().z() > -120.0F);
        // The run time and position freeze on game over.
        const float z = game.player().z();
        const float t = game.runTime();
        advance(game, 60);
        CHECK(game.player().z() == z);
        CHECK(game.runTime() == t);
    }
}

TEST_CASE("Jumping clears the low bar; dodging passes the wall", "[game][assets]") {
    installFakeGl();
    // Find a seed whose first non-start chunk (the fourth slot: behind, under, next are start
    // chunks) is cube_wall so the scenario is deterministic.
    std::optional<std::uint32_t> wallSeed;
    for (std::uint32_t seed = 1; seed < 200 && !wallSeed; ++seed) {
        const Game probe = makeGame(seed);
        std::vector<const game::Chunk*> slots;
        for (const game::Chunk& c : probe.track().chunks()) {
            slots.push_back(&c);
        }
        std::ranges::sort(slots, [](const game::Chunk* a, const game::Chunk* b) {
            return a->zStart > b->zStart;
        });
        if (slots[3]->data->name == "cube_wall") {
            wallSeed = seed;
        }
    }
    REQUIRE(wallSeed.has_value());
    const std::uint32_t seed = wallSeed.value_or(0);

    // cube_wall: a 0.36 m bar across lanes -2 and 0 at local z = -3, then 1 m cubes in lanes 0
    // and 2 at local z = -9. The fourth slot covers world z in [-36, -24): bar at z = -27,
    // wall at z = -33. Left lane is open at the wall.
    SECTION("no input: the bar ends the run") {
        Game game = makeGame(seed);
        advance(game, 60 * 5); // 40 m
        CHECK(game.state() == GameState::GameOver);
        CHECK(game.player().z() > -28.0F);
        CHECK(game.player().z() < -26.0F);
    }
    SECTION("jump over the bar, then step left before the wall") {
        Game game = makeGame(seed);
        // Run to ~1.5 m before the bar, jump (0.6 s airtime covers 4.8 m), land past it.
        while (game.player().z() > -25.5F) {
            game.update(kDt, Input{});
        }
        game.update(kDt, Input{.jump = true});
        while (game.player().z() > -29.0F) {
            game.update(kDt, Input{});
            REQUIRE(game.state() == GameState::Running);
        }
        game.update(kDt, Input{.left = true});
        while (game.player().z() > -35.0F) {
            game.update(kDt, Input{});
        }
        CHECK(game.state() == GameState::Running); // past the wall in the open lane
        CHECK(game.player().lane() == -1);
    }
}

TEST_CASE("F1 toggles the collider overlay", "[game][assets]") {
    installFakeGl();
    Renderer renderer = makeRenderer();
    Game game = makeGame(7);
    CHECK_FALSE(game.debugDraw());

    renderer.beginFrame(1280, 720, game.camera());
    game.render(renderer);
    CHECK(renderer.endFrame().wireframes == 0);

    game.update(kDt, Input{.toggleDebug = true});
    CHECK(game.debugDraw());
    renderer.beginFrame(1280, 720, game.camera());
    game.render(renderer);
    const FrameStats on = renderer.endFrame();
    CHECK(on.wireframes >= 1); // at least the player box; cubes once a non-empty chunk is near
    CHECK(on.drawCalls == on.submitted + on.wireframes + on.hudElements);

    game.update(kDt, Input{.toggleDebug = true});
    CHECK_FALSE(game.debugDraw());
    renderer.beginFrame(1280, 720, game.camera());
    game.render(renderer);
    CHECK(renderer.endFrame().wireframes == 0);
}

// ------------------------------------------------------------------ M2.7: game over + restart
TEST_CASE("Game over ignores everything but restart and the debug toggle", "[game][assets]") {
    installFakeGl();
    Game game = makeGame(7);
    advance(game, 30);
    game.endRun();
    REQUIRE(game.state() == GameState::GameOver);
    const float z = game.player().z();
    const float x = game.player().x();
    const int lane = game.player().lane();
    const float t = game.runTime();
    const engine::Camera cam = game.camera();

    advance(game, 120, Input{.left = true, .jump = true});
    advance(game, 120, Input{.right = true});
    CHECK(game.state() == GameState::GameOver);
    CHECK(game.player().z() == z);
    CHECK(game.player().x() == x);
    CHECK(game.player().lane() == lane);
    CHECK(game.player().y() == 0.0F);
    CHECK(game.runTime() == t);
    CHECK(game.camera().position == cam.position);
    CHECK(game.camera().target == cam.target);
    CHECK_THAT(game.distance(), Catch::Matchers::WithinAbs(static_cast<double>(-z), 1e-6));

    SECTION("F1 still works on the game-over screen") {
        game.update(kDt, Input{.toggleDebug = true});
        CHECK(game.debugDraw());
        CHECK(game.state() == GameState::GameOver);
    }
    SECTION("endRun twice is one game over") {
        game.endRun();
        CHECK(game.state() == GameState::GameOver);
        CHECK(game.runTime() == t);
    }
}

TEST_CASE("The clear colour tells the state apart", "[game][assets]") {
    installFakeGl();
    Renderer renderer = makeRenderer();
    Game game = makeGame(7);

    renderer.beginFrame(1280, 720, game.camera());
    game.render(renderer);
    (void)renderer.endFrame();
    const math::Vec3 running = g.lastClearColor;

    game.endRun();
    renderer.beginFrame(1280, 720, game.camera());
    game.render(renderer);
    (void)renderer.endFrame();
    // render() sets the colour the *next* beginFrame clears with; one more frame shows it.
    renderer.beginFrame(1280, 720, game.camera());
    game.render(renderer);
    (void)renderer.endFrame();
    const math::Vec3 over = g.lastClearColor;
    CHECK_FALSE(over == running);

    game.update(kDt, Input{.restart = true});
    renderer.beginFrame(1280, 720, game.camera());
    game.render(renderer);
    (void)renderer.endFrame();
    renderer.beginFrame(1280, 720, game.camera());
    game.render(renderer);
    (void)renderer.endFrame();
    CHECK(g.lastClearColor == running);
}

TEST_CASE("Ten restarts leak nothing and each starts a clean run", "[game][assets]") {
    installFakeGl();
    Renderer renderer = makeRenderer();
    Game game = makeGame(100);
    const std::uint32_t first = game.seed();

    const auto frame = [&](const Input& input) {
        g.modelMatrices.clear();
        g.drawVaos.clear();
        game.update(kDt, input);
        renderer.beginFrame(1280, 720, game.camera());
        game.render(renderer);
        (void)renderer.endFrame();
    };
    // Warm-up: one run into a game over and back, so every path has sized its containers.
    while (game.state() == GameState::Running) {
        frame(Input{});
    }
    frame(Input{.restart = true});
    REQUIRE(game.state() == GameState::Running);

    const std::size_t before = g_allocations;
    for (int run = 0; run < 10; ++run) {
        int frames = 0;
        while (game.state() == GameState::Running && frames < 60 * 60) {
            frame(Input{.left = frames % 50 == 0, .jump = frames % 37 == 0});
            ++frames;
        }
        if (game.state() != GameState::GameOver) {
            game.endRun(); // a run that survived a minute still has to restart cleanly
        }
        frame(Input{});
        frame(Input{.restart = true});
    }
    const std::size_t allocations = g_allocations - before;

    CHECK(allocations == 0);
    CHECK(game.state() == GameState::Running);
    CHECK(game.seed() == first + 11); // the warm-up restart plus ten more
    CHECK(game.runTime() <= kDt + 1e-6F);
    CHECK(game.player().z() >= -0.5F);
    CHECK(game.player().lane() == 0);
    CHECK(game.player().y() == 0.0F);
    CHECK(game.track().backZ() == 0.0F);
    for (const game::Chunk& c : game.track().chunks()) {
        REQUIRE(c.data != nullptr);
        CHECK(c.data->hasTag("cube"));
    }
}

// ------------------------------------------------------------------ M2.8: the distance meter
TEST_CASE("The HUD shows the distance in every state", "[game][assets]") {
    installFakeGl();
    Renderer renderer = makeRenderer();
    Game game = makeGame(7);

    const auto hudGlyphs = [&] {
        renderer.beginFrame(1280, 720, game.camera());
        game.render(renderer);
        return renderer.endFrame().hudElements;
    };

    // The HUD is drawn last, so the last `n` draws of a frame are its glyphs, 'm' first. Distinct
    // digits use distinct meshes (VAOs), which is how "16 m" is told apart from "00 m".
    const auto distinctHudVaos = [&](int glyphs) {
        std::set<GLuint> vaos(g.drawVaos.end() - glyphs, g.drawVaos.end());
        return vaos.size();
    };

    CHECK(hudGlyphs() == 2); // "0 m" before the first update
    CHECK(distinctHudVaos(2) == 2);
    advance(game, 60 * 2); // 2 s at 8 m/s = 16 m, still inside the obstacle-free start chunks
    REQUIRE(game.state() == GameState::Running);
    CHECK_THAT(game.distance(), Catch::Matchers::WithinAbs(16.0, 0.5));
    g.drawVaos.clear();
    CHECK(hudGlyphs() == 3);        // "16 m"
    CHECK(distinctHudVaos(3) == 3); // 'm', '6', '1' are three different meshes
    // The glyph next to the 'm' is the units digit: at 16 m it must differ from the tens digit.
    CHECK(g.drawVaos[g.drawVaos.size() - 2] != g.drawVaos[g.drawVaos.size() - 1]);

    game.endRun();
    CHECK(hudGlyphs() == 3); // the final distance stays on the game-over screen
    advance(game, 60);
    CHECK(hudGlyphs() == 3);

    game.update(kDt, Input{.restart = true});
    CHECK(game.distance() < 1.0F);
    CHECK(hudGlyphs() == 2); // back to "0 m"
}

// ------------------------------------------------------------------ M2.9: difficulty
TEST_CASE("Speed follows the difficulty curve and resets on restart", "[game][assets]") {
    installFakeGl();
    Game game = makeGame(3);
    const game::Difficulty curve{};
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
    game.update(kDt, Input{.restart = true});
    CHECK(game.speed() == curve.baseSpeed);
}

TEST_CASE("Sub-stepping keeps collision honest at the clamped dt", "[game][assets]") {
    installFakeGl();
    // A game that has run far enough to be at the speed cap, then one clamped 1/20 s frame:
    // 16 m/s * 0.05 s = 0.8 m, more than the 0.36 m depth of the low bar. Without sub-steps a
    // frame could jump over it; with kMaxStep = 0.3 m each frame is split into >= 3 checks.
    STATIC_CHECK(Game::kMaxStep <= 0.36F);
    STATIC_CHECK(game::Difficulty{}.maxSpeed * engine::FrameTimer::kMaxDelta > 0.36F);

    // Build the exact situation: find a seed whose fourth slot is cube_wall, then place the
    // player 0.5 m before the bar in lane 0 by running at the clamped dt from the start.
    std::optional<std::uint32_t> wallSeed;
    for (std::uint32_t seed = 1; seed < 200 && !wallSeed; ++seed) {
        const Game probe = makeGame(seed);
        std::vector<const game::Chunk*> slots;
        for (const game::Chunk& c : probe.track().chunks()) {
            slots.push_back(&c);
        }
        std::ranges::sort(slots, [](const game::Chunk* a, const game::Chunk* b) {
            return a->zStart > b->zStart;
        });
        if (slots[3]->data->name == "cube_wall") {
            wallSeed = seed;
        }
    }
    REQUIRE(wallSeed.has_value());
    Game game = makeGame(wallSeed.value_or(0));
    // The bar spans world z in [-27.18, -26.82] (box depth 0.62 * 0.6 at z = -27). Run with the
    // clamped dt until the run ends; the hit must land inside the bar, never past it.
    int frames = 0;
    while (game.state() == GameState::Running && frames < 2000) {
        game.update(engine::FrameTimer::kMaxDelta, Input{});
        ++frames;
    }
    REQUIRE(game.state() == GameState::GameOver);
    CHECK(game.player().z() > -27.5F);
    CHECK(game.player().z() < -26.4F);
}
