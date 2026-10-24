// M2.1: game::Game skeleton. State machine and run time are pure logic; create() and render()
// go through a fake GL table (Mesh upload, Renderer draw calls) with the real assets/ copy.

#include "engine/camera/camera.hpp"
#include "engine/gl/gl.hpp"
#include "engine/math/mat4.hpp"
#include "engine/math/vec.hpp"
#include "engine/renderer/renderer.hpp"
#include "game/game.hpp"
#include "platform/fs/fs.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <cstdlib>
#include <filesystem>
#include <optional>
#include <set>
#include <type_traits>
#include <utility>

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
    int vaoBinds{0}; // non-zero binds
};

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
GLint APIENTRY fakeGetUniformLocation(GLuint /*program*/, const GLchar* /*name*/) {
    return 0;
}
void APIENTRY fakeUniform1i(GLint /*loc*/, GLint /*v*/) {}
void APIENTRY fakeUniform1f(GLint /*loc*/, GLfloat /*v*/) {}
void APIENTRY fakeUniform3f(GLint /*loc*/, GLfloat /*a*/, GLfloat /*b*/, GLfloat /*c*/) {}
void APIENTRY fakeUniformMatrix4fv(GLint /*loc*/, GLsizei /*n*/, GLboolean /*t*/,
                                   const GLfloat* /*v*/) {}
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
}
void APIENTRY fakeViewport(GLint /*x*/, GLint /*y*/, GLsizei /*w*/, GLsizei /*h*/) {}
void APIENTRY fakeClearColor(GLfloat /*r*/, GLfloat /*g*/, GLfloat /*b*/, GLfloat /*a*/) {}
void APIENTRY fakeClear(GLbitfield /*mask*/) {}
void APIENTRY fakeEnable(GLenum /*cap*/) {}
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

    CHECK(stats.submitted == 200);
    CHECK(stats.drawCalls == 200);
    CHECK(stats.vaoBinds == 1); // one mesh, sorted into one run
    CHECK(g.drawCalls == 200);
    CHECK(game.runTime() == before);
    CHECK(game.state() == GameState::Running);

    SECTION("the same again on the game-over screen") {
        game.endRun();
        renderer.beginFrame(1280, 720, game.camera());
        game.render(renderer);
        CHECK(renderer.endFrame().submitted == 200);
    }
}

TEST_CASE("Game::camera looks at the scene from a distance", "[game][assets]") {
    installFakeGl();
    const Game game = makeGame();
    const engine::Camera& cam = game.camera();

    // The grid is centred on the origin: it must be in front of the camera (view-space -Z).
    const math::Vec3 originInView = math::transformPoint(cam.view(), math::Vec3{});
    CHECK(originInView.z < 0.0F);
    // Far enough back to see a 50 x 25 m grid, not so far it vanishes in the far plane.
    const float distance = math::length(cam.position - cam.target);
    CHECK(distance > 20.0F);
    CHECK(distance < cam.zFar);
    CHECK(cam.up == math::Vec3{.x = 0.0F, .y = 1.0F, .z = 0.0F});
}
