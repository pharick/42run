// M1.9: engine::Renderer, the frame and its lists: what create loads and releases, beginFrame's
// setup, the lit list sorted by mesh with its uniforms, the fog, the wireframe overlay, the
// brightness zones and the point lights. Every frame goes through support/renderer_fake.hpp, a
// fake GL table that records the calls endFrame issues in order: the real shaders, palette and
// font atlas from assets/ go through it (compile and link always succeed there) and the meshes
// are tiny inline triangles. The interface is in test_renderer_ui.cpp, the sky, glass and post
// passes in test_renderer_passes.cpp.

#include "engine/gpu/mesh.hpp"
#include "engine/math/mat4.hpp"
#include "engine/math/transform.hpp"
#include "engine/math/vec.hpp"
#include "engine/render/camera.hpp"
#include "engine/render/renderer.hpp"
#include "platform/fs/fs.hpp"
#include "support/capture_stderr.hpp"
#include "support/renderer_fake.hpp"
#include "support/temp_dir.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using engine::BrightnessZone;
using engine::FrameStats;
using engine::PointLight;
using engine::Renderer;
using math::Mat4;
using math::Vec3;
using rendererfake::approxEq;
using rendererfake::DrawCall;
using rendererfake::g;
using rendererfake::installFakeGl;
using rendererfake::kLocBrightnessZoneCount;
using rendererfake::kLocBrightnessZones;
using rendererfake::kLocCameraPosition;
using rendererfake::kLocEmissiveLightMask;
using rendererfake::kLocFogColor;
using rendererfake::kLocFogEnd;
using rendererfake::kLocFogStart;
using rendererfake::kLocLightDirection;
using rendererfake::kLocModel;
using rendererfake::kLocNormal;
using rendererfake::kLocPalette;
using rendererfake::kLocPointLightColors;
using rendererfake::kLocPointLightCount;
using rendererfake::kLocPointLightPositions;
using rendererfake::kLocViewProjection;
using rendererfake::listVaoBinds;
using rendererfake::makeScene;
using rendererfake::Scene;
using rendererfake::uploadsAt;
using rendererfake::v3;

namespace {

// ------------------------------------------------------------------ helpers
std::size_t countTrace(const std::string& prefix) {
    return static_cast<std::size_t>(std::ranges::count_if(
        g.trace, [&](const std::string& s) { return s.starts_with(prefix); }));
}

} // namespace

// ------------------------------------------------------------------ type contract
static_assert(!std::is_copy_constructible_v<Renderer>);
static_assert(!std::is_copy_assignable_v<Renderer>);
static_assert(std::is_nothrow_move_constructible_v<Renderer>);
static_assert(std::is_nothrow_move_assignable_v<Renderer>);

// ------------------------------------------------------------------ create
TEST_CASE("Renderer::create loads four shader programs, the palette, the mask and two atlases",
          "[engine][renderer][assets]") {
    installFakeGl();
    const fs::path root = platform::fs::assetRoot();

    SECTION("from the real asset root") {
        const std::optional<Renderer> renderer = Renderer::create(root);
        CHECK(renderer.has_value());
        CHECK(g.livePrograms.size() == 4); // objects + sky + post + ui
        // palette + emissive light mask + skyline mask (M4.11b) + font atlas + picture atlas
        CHECK(g.liveTextures.size() == 5);
        CHECK(g.liveFramebuffers.empty()); // the target waits for the first frame's size
    }
    SECTION("fails cleanly when the assets are missing") {
        const std::optional<Renderer> renderer = Renderer::create(root / "does_not_exist");
        CHECK_FALSE(renderer.has_value());
        CHECK(g.livePrograms.empty());
        CHECK(g.liveTextures.empty());
    }
    SECTION("fails cleanly when only the emissive mask is missing, naming it") {
        // A root with the shaders and the palette, but no images/emissive_light_mask.bmp: the
        // program and the palette texture made before the failure must be released again.
        const TempDir dir;
        fs::create_directories(dir.path() / "shaders");
        fs::create_directories(dir.path() / "images");
        for (const char* file : {"shaders/objects.vert", "shaders/objects.frag", "shaders/sky.vert",
                                 "shaders/sky.frag", "shaders/post.vert", "shaders/post.frag",
                                 "shaders/ui.vert", "shaders/ui.frag", "images/palette.bmp"}) {
            fs::copy_file(root / file, dir.path() / file);
        }

        const CaptureStderr err;
        const std::optional<Renderer> renderer = Renderer::create(dir.path());
        CHECK_FALSE(renderer.has_value());
        CHECK(err.str().find("emissive_light_mask.bmp") != std::string::npos);
        CHECK(g.livePrograms.empty());
        CHECK(g.liveTextures.empty());
    }
    SECTION("fails cleanly when only the sky shaders are missing, naming one") {
        // The objects program is linked before the sky pair is found missing: it must go again.
        const TempDir dir;
        fs::create_directories(dir.path() / "shaders");
        fs::create_directories(dir.path() / "images");
        for (const char* file : {"shaders/objects.vert", "shaders/objects.frag",
                                 "images/palette.bmp", "images/emissive_light_mask.bmp"}) {
            fs::copy_file(root / file, dir.path() / file);
        }

        const CaptureStderr err;
        const std::optional<Renderer> renderer = Renderer::create(dir.path());
        CHECK_FALSE(renderer.has_value());
        CHECK(err.str().find("sky.") != std::string::npos);
        CHECK(g.livePrograms.empty());
        CHECK(g.liveTextures.empty());
    }
    SECTION("fails cleanly when only the post shaders are missing, naming one") {
        // The objects and sky programs are linked before the post pair is found missing.
        const TempDir dir;
        fs::create_directories(dir.path() / "shaders");
        fs::create_directories(dir.path() / "images");
        for (const char* file : {"shaders/objects.vert", "shaders/objects.frag", "shaders/sky.vert",
                                 "shaders/sky.frag", "images/palette.bmp",
                                 "images/emissive_light_mask.bmp", "images/skyline.bmp"}) {
            fs::copy_file(root / file, dir.path() / file);
        }

        const CaptureStderr err;
        const std::optional<Renderer> renderer = Renderer::create(dir.path());
        CHECK_FALSE(renderer.has_value());
        CHECK(err.str().find("post.") != std::string::npos);
        CHECK(g.livePrograms.empty());
        CHECK(g.liveTextures.empty());
    }
    SECTION("fails cleanly when only the interface shaders are missing, naming one") {
        // M4.17a: the objects, sky and post programs are linked before the ui pair is found
        // missing.
        const TempDir dir;
        fs::create_directories(dir.path() / "shaders");
        fs::create_directories(dir.path() / "images");
        for (const char* file :
             {"shaders/objects.vert", "shaders/objects.frag", "shaders/sky.vert",
              "shaders/sky.frag", "shaders/post.vert", "shaders/post.frag", "images/palette.bmp",
              "images/emissive_light_mask.bmp", "images/skyline.bmp"}) {
            fs::copy_file(root / file, dir.path() / file);
        }

        const CaptureStderr err;
        const std::optional<Renderer> renderer = Renderer::create(dir.path());
        CHECK_FALSE(renderer.has_value());
        CHECK(err.str().find("ui.") != std::string::npos);
        CHECK(g.livePrograms.empty());
        CHECK(g.liveTextures.empty());
    }
    SECTION("fails cleanly when only the skyline mask is missing, naming it") {
        // M4.11b: the sky's shaders are there and its picture is not. The programs and the
        // textures made before the failure must go again.
        const TempDir dir;
        fs::create_directories(dir.path() / "shaders");
        fs::create_directories(dir.path() / "images");
        for (const char* file :
             {"shaders/objects.vert", "shaders/objects.frag", "shaders/sky.vert",
              "shaders/sky.frag", "shaders/post.vert", "shaders/post.frag", "shaders/ui.vert",
              "shaders/ui.frag", "images/palette.bmp", "images/emissive_light_mask.bmp"}) {
            fs::copy_file(root / file, dir.path() / file);
        }

        const CaptureStderr err;
        const std::optional<Renderer> renderer = Renderer::create(dir.path());
        CHECK_FALSE(renderer.has_value());
        CHECK(err.str().find("skyline.bmp") != std::string::npos);
        CHECK(std::ranges::count(err.str(), '\n') == 1); // loadBmp's line and no second one
        CHECK(g.livePrograms.empty());
        CHECK(g.liveTextures.empty());
    }
    SECTION("fails cleanly when only the font atlas is missing, naming it") {
        // M4.17b: the four programs and two textures made before the failure must go again.
        const TempDir dir;
        fs::create_directories(dir.path() / "shaders");
        fs::create_directories(dir.path() / "images");
        for (const char* file : {"shaders/objects.vert", "shaders/objects.frag", "shaders/sky.vert",
                                 "shaders/sky.frag", "shaders/post.vert", "shaders/post.frag",
                                 "shaders/ui.vert", "shaders/ui.frag", "images/palette.bmp",
                                 "images/emissive_light_mask.bmp", "images/skyline.bmp"}) {
            fs::copy_file(root / file, dir.path() / file);
        }

        const CaptureStderr err;
        const std::optional<Renderer> renderer = Renderer::create(dir.path());
        CHECK_FALSE(renderer.has_value());
        CHECK(err.str().find("ui.bmp") != std::string::npos);
        CHECK(std::ranges::count(err.str(), '\n') == 1); // loadBmp's line and no second one
        CHECK(g.livePrograms.empty());
        CHECK(g.liveTextures.empty());
    }
    SECTION("releases its GL objects when destroyed") {
        {
            const std::optional<Renderer> renderer = Renderer::create(root);
            REQUIRE(renderer.has_value());
        }
        CHECK(g.livePrograms.empty());
        CHECK(g.liveTextures.empty());
    }
}

// ------------------------------------------------------------------ beginFrame
TEST_CASE("beginFrame sets up the frame and remembers the camera", "[engine][renderer][assets]") {
    installFakeGl();
    Scene s = makeScene();
    s.camera.position = v3(0, 3, 8);

    SECTION("viewport, the horizon as clear color, clear, depth test and culling") {
        // The sky covers every pixel; the clear color is its horizon, so a frame whose sky
        // program failed to reload still shows the fog color and not garbage.
        s.renderer.setAtmosphere({.sky = {.zenith = v3(0.9F, 0.8F, 0.7F),
                                          .horizon = v3(0.1F, 0.2F, 0.3F),
                                          .ground = v3(0.6F, 0.5F, 0.4F)}});
        s.renderer.beginFrame(1280, 720, s.camera);

        REQUIRE(g.viewports.size() == 1);
        CHECK(g.viewports[0] == std::array<GLint, 4>{0, 0, 1280, 720});
        REQUIRE(g.clearColors.size() == 1);
        CHECK(g.clearColors[0] == std::array<float, 4>{0.1F, 0.2F, 0.3F, 1.0F});
        REQUIRE(g.clears.size() == 1);
        CHECK((g.clears[0] & GL_COLOR_BUFFER_BIT) != 0U);
        CHECK((g.clears[0] & GL_DEPTH_BUFFER_BIT) != 0U);
        CHECK(g.enabled.contains(GL_DEPTH_TEST));
        CHECK(g.enabled.contains(GL_CULL_FACE));
        // ClearColor must come before Clear or the new color applies next frame only.
        const auto clearColorAt = std::ranges::find(g.trace, "ClearColor");
        const auto clearAt = std::ranges::find(g.trace, "Clear");
        CHECK(clearColorAt < clearAt);
    }
    SECTION("the uploaded view-projection matches the camera at the framebuffer's aspect") {
        s.renderer.beginFrame(1600, 900, s.camera);
        (void)s.renderer.endFrame();
        const std::vector<Mat4> vp = uploadsAt(kLocViewProjection);
        REQUIRE(vp.size() == 1); // the camera for the world; the canvas has its own uniform
        CHECK(approxEq(s.camera.viewProjection(1600.0F / 900.0F), vp[0].m));
    }
    SECTION("a 0 x 0 framebuffer (minimised window) draws nothing and keeps the aspect sane") {
        // M4.6: there is no target of that size to draw into, so the frame is skipped whole.
        s.renderer.beginFrame(0, 0, s.camera);
        s.renderer.submitMesh(s.a, Mat4::identity());
        const FrameStats stats = s.renderer.endFrame();
        CHECK(stats.drawCalls == 0);
        CHECK(g.draws.empty());
        CHECK(g.skyDraws.empty());
        CHECK(g.postDraws.empty());
        CHECK(uploadsAt(kLocViewProjection).empty());
        CHECK(s.renderer.canvasWidth() == Renderer::kCanvasHeight); // aspect 1, not a division by 0
    }
}

// ------------------------------------------------------------------ submit + endFrame
TEST_CASE("endFrame draws every submitted item grouped by mesh", "[engine][renderer][assets]") {
    installFakeGl();
    Scene s = makeScene();
    const GLuint vaoA = s.a.vao();
    const GLuint vaoB = s.b.vao();
    REQUIRE(vaoA != vaoB);

    const Mat4 mA0 = math::translate(v3(-2, 0, 0));
    const Mat4 mB0 = math::translate(v3(0, 0, -5));
    const Mat4 mA1 = math::translate(v3(2, 0, 0));
    const Mat4 mB1 = math::translate(v3(0, 0, -10));

    s.renderer.beginFrame(1280, 720, s.camera);
    s.renderer.submitMesh(s.b, mB0); // interleaved on purpose
    s.renderer.submitMesh(s.a, mA0);
    s.renderer.submitMesh(s.b, mB1);
    s.renderer.submitMesh(s.a, mA1);
    const FrameStats stats = s.renderer.endFrame();

    SECTION("stats: four submits, four draws, one VAO bind per mesh") {
        CHECK(stats.submitted == 4);
        CHECK(stats.drawCalls == 4);
        CHECK(stats.vaoBinds == 2);
        CHECK(s.renderer.lastFrameStats().submitted == stats.submitted);
        CHECK(s.renderer.lastFrameStats().drawCalls == stats.drawCalls);
        CHECK(s.renderer.lastFrameStats().vaoBinds == stats.vaoBinds);
    }
    SECTION("the GL trace: each VAO bound once, draws grouped, VAO unbound at the end") {
        REQUIRE(g.draws.size() == 4);
        // Sorted by VAO id, so the mesh created first comes first.
        CHECK(g.draws[0].vao == vaoA);
        CHECK(g.draws[1].vao == vaoA);
        CHECK(g.draws[2].vao == vaoB);
        CHECK(g.draws[3].vao == vaoB);
        for (const DrawCall& d : g.draws) {
            CHECK(d.mode == GL_TRIANGLES);
            CHECK(d.type == GL_UNSIGNED_INT);
        }
        CHECK(g.draws[0].count == s.a.indexCount());
        CHECK(g.draws[2].count == s.b.indexCount());
        // The lists unbind nothing themselves; the interface pass, the frame's last, leaves
        // no VAO bound.
        CHECK(listVaoBinds() == std::vector<GLuint>{vaoA, vaoB});
        CHECK(g.boundVao == 0);
    }
    SECTION("per-draw uniforms follow the sorted order; normal matrices match the models") {
        const std::vector<Mat4> models = uploadsAt(kLocModel);
        const std::vector<Mat4> normals = uploadsAt(kLocNormal);
        REQUIRE(models.size() == 4);
        REQUIRE(normals.size() == 4);
        // Both A items first (in their submit order), then both B items.
        CHECK(approxEq(mA0, models[0].m));
        CHECK(approxEq(mA1, models[1].m));
        CHECK(approxEq(mB0, models[2].m));
        CHECK(approxEq(mB1, models[3].m));
        for (std::size_t i = 0; i < 4; ++i) {
            CHECK(approxEq(math::normalMatrix(models[i]), normals[i].m));
        }
        // Each model matrix is uploaded before its draw call.
        const auto firstDraw = std::ranges::find(g.trace, "DrawElements " + std::to_string(vaoA));
        const auto firstModel =
            std::ranges::find(g.trace, "UniformMatrix4fv " + std::to_string(kLocModel));
        CHECK(firstModel < firstDraw);
    }
    SECTION("per-frame uniforms and both textures are set once, after use()") {
        // The sky program, the objects program, the post program, the objects program again for
        // the wireframes and the interface program (M4.17a). The HUD pass went with M4.17d.
        CHECK(countTrace("UseProgram") == 5);
        CHECK(uploadsAt(kLocViewProjection).size() == 1); // the world camera
        // Three vec3s: the light direction, the eye for the fog and the fog color.
        REQUIRE(g.vec3s.size() == 3);
        CHECK(g.vec3s[0].first == kLocLightDirection);
        const Vec3 sun = engine::kDefaultLightDirection;
        CHECK(g.vec3s[0].second == std::array<float, 3>{sun.x, sun.y, sun.z});
        CHECK(g.vec3s[1].first == kLocCameraPosition);
        CHECK(g.vec3s[2].first == kLocFogColor);
        // The palette on unit 0 and the emissive light mask on unit 1: each sampler uniform
        // names its unit and each unit holds a different texture.
        // The two samplers once each; the zone and light counts twice each (the solids, then 0
        // for the overlays); and the post pass's scene, depth and normal samplers.
        REQUIRE(g.ints.size() == 9);
        CHECK(std::ranges::count(g.ints, std::pair<GLint, int>{kLocPalette, 0}) == 1);
        CHECK(std::ranges::count(g.ints, std::pair<GLint, int>{kLocEmissiveLightMask, 1}) == 1);
        // What a unit holds when the frame ends is its last bind: the target's two textures are
        // bound once when it is made, on whichever unit was active.
        const auto onUnit = [](GLenum unit) {
            return std::ranges::find_if(g.textureBinds.rbegin(), g.textureBinds.rend(),
                                        [unit](const auto& bind) { return bind.first == unit; });
        };
        const auto palette = onUnit(GL_TEXTURE0);
        const auto mask = onUnit(GL_TEXTURE1);
        REQUIRE(palette != g.textureBinds.rend());
        REQUIRE(mask != g.textureBinds.rend());
        CHECK(palette->second != mask->second);
        CHECK(g.liveTextures.contains(palette->second));
        CHECK(g.liveTextures.contains(mask->second));
        // use() precedes every uniform upload and the texture bind (beginFrame's setup calls
        // come first in the trace, which is fine). The objects program's use() is the second
        // one, after the sky's draw, and its first uniform follows it.
        const auto useAt = std::ranges::find(g.trace, "UseProgram");
        const auto firstUniform = std::ranges::find_if(
            g.trace, [](const std::string& e) { return e.starts_with("Uniform"); });
        CHECK(useAt < firstUniform);
        const auto objectsUseAt = std::find(useAt + 1, g.trace.end(), "UseProgram");
        REQUIRE(objectsUseAt != g.trace.end());
        const auto skyDrawAt = std::ranges::find_if(
            g.trace, [](const std::string& e) { return e.starts_with("DrawArrays"); });
        CHECK(skyDrawAt < objectsUseAt);
        CHECK(objectsUseAt <
              std::ranges::find(g.trace, "Uniform1i " + std::to_string(kLocPalette)));
        CHECK(std::find(objectsUseAt, g.trace.end(), "BindTexture") != g.trace.end());
    }
}

TEST_CASE("Fog: the solids get the fog, the overlays none, the color is the sky's horizon",
          "[engine][renderer][assets]") {
    installFakeGl();
    Scene s = makeScene();
    STATIC_CHECK(engine::kNoFog == 1.0e9F);
    // Every Uniform1f upload at `loc`, in call order.
    const auto floatsAt = [](GLint loc) {
        std::vector<float> out;
        for (const auto& [location, value] : g.floats) {
            if (location == loc) {
                out.push_back(value);
            }
        }
        return out;
    };

    SECTION("no fog by default: every pass uploads kNoFog twice") {
        s.renderer.beginFrame(800, 600, s.camera);
        s.renderer.submitMesh(s.a, Mat4::identity());
        (void)s.renderer.endFrame();
        CHECK(floatsAt(kLocFogStart) == std::vector<float>{engine::kNoFog, engine::kNoFog});
        CHECK(floatsAt(kLocFogEnd) == std::vector<float>{engine::kNoFog, engine::kNoFog});
    }
    SECTION("the atmosphere's fog is the solids' pass; the wireframe pass gets kNoFog") {
        s.renderer.setAtmosphere({.fogStart = 35.0F, .fogEnd = 75.0F});
        s.renderer.beginFrame(800, 600, s.camera);
        s.renderer.submitMesh(s.a, Mat4::identity());
        s.renderer.submitWireframe(s.a, Mat4::identity());
        (void)s.renderer.endFrame();
        CHECK(floatsAt(kLocFogStart) == std::vector<float>{35.0F, engine::kNoFog});
        CHECK(floatsAt(kLocFogEnd) == std::vector<float>{75.0F, engine::kNoFog});
        // The fog is set before the first solid draw, and cleared between it and the wireframe.
        const auto firstDraw = std::ranges::find_if(
            g.trace, [](const std::string& e) { return e.starts_with("DrawElements"); });
        const auto fogEnd = std::ranges::find(g.trace, "Uniform1f " + std::to_string(kLocFogEnd));
        const auto noFog =
            std::find(fogEnd + 1, g.trace.end(), "Uniform1f " + std::to_string(kLocFogEnd));
        const auto lineMode = std::ranges::find(g.trace, "PolygonMode " + std::to_string(GL_LINE));
        REQUIRE(noFog != g.trace.end());
        CHECK(fogEnd < firstDraw);
        CHECK(firstDraw < noFog);
        CHECK(noFog < lineMode);
    }
    SECTION("the fog color is the sky's horizon, and the eye is the camera's") {
        s.renderer.setAtmosphere({.sky = {.zenith = v3(0.9F, 0.8F, 0.7F),
                                          .horizon = v3(0.2F, 0.3F, 0.4F),
                                          .ground = v3(0.6F, 0.5F, 0.4F)}});
        s.camera.position = v3(1.0F, 2.5F, -40.0F);
        s.renderer.beginFrame(800, 600, s.camera);
        s.renderer.submitMesh(s.a, Mat4::identity());
        (void)s.renderer.endFrame();
        const auto find = [](GLint loc) {
            return std::ranges::find_if(g.vec3s, [loc](const auto& v) { return v.first == loc; });
        };
        REQUIRE(find(kLocFogColor) != g.vec3s.end());
        REQUIRE(find(kLocCameraPosition) != g.vec3s.end());
        CHECK(find(kLocFogColor)->second == std::array<float, 3>{0.2F, 0.3F, 0.4F});
        CHECK(find(kLocCameraPosition)->second == std::array<float, 3>{1.0F, 2.5F, -40.0F});
    }
    SECTION("the fog is read every frame, like the sky") {
        s.renderer.setAtmosphere({.fogStart = 10.0F, .fogEnd = 20.0F});
        s.renderer.beginFrame(800, 600, s.camera);
        (void)s.renderer.endFrame();
        s.renderer.setAtmosphere({.fogStart = 30.0F, .fogEnd = 60.0F});
        s.renderer.beginFrame(800, 600, s.camera);
        (void)s.renderer.endFrame();
        const std::vector<float> starts = floatsAt(kLocFogStart);
        REQUIRE(starts.size() == 4);
        CHECK(starts[0] == 10.0F);
        CHECK(starts[2] == 30.0F);
    }
}

TEST_CASE("Renderer frames are independent", "[engine][renderer][assets]") {
    installFakeGl();
    Scene s = makeScene();

    SECTION("an empty frame still clears and draws nothing") {
        s.renderer.beginFrame(800, 600, s.camera);
        const FrameStats stats = s.renderer.endFrame();
        CHECK(stats.submitted == 0);
        CHECK(stats.drawCalls == 0);
        CHECK(stats.vaoBinds == 0);
        CHECK(g.draws.empty());
        CHECK(g.skyDraws.size() == 1); // nothing submitted: the sky is still the whole picture
        CHECK(g.clears.size() == 1);
        CHECK(g.boundVao == 0);
    }
    SECTION("beginFrame discards what the previous frame submitted") {
        s.renderer.beginFrame(800, 600, s.camera);
        s.renderer.submitMesh(s.a, Mat4::identity());
        s.renderer.submitMesh(s.b, Mat4::identity());
        s.renderer.submitMesh(s.a, Mat4::identity());
        CHECK(s.renderer.lastFrameStats().submitted == 3);

        s.renderer.beginFrame(800, 600, s.camera); // no endFrame in between
        CHECK(s.renderer.lastFrameStats().submitted == 0);
        const FrameStats stats = s.renderer.endFrame();
        CHECK(stats.drawCalls == 0);
        CHECK(g.draws.empty());
    }
    SECTION("the light and the sky are read every frame") {
        s.renderer.setAtmosphere({
            .sky = {.zenith = v3(0, 0, 1), .horizon = v3(1, 1, 1), .ground = v3(0, 0, 0)},
            .lightDirection = math::normalize(v3(0, 1, 0)),
        });
        s.renderer.beginFrame(800, 600, s.camera);
        (void)s.renderer.endFrame();
        // The light direction, the eye and the fog color: the light is the first of the three.
        REQUIRE(g.vec3s.size() == 3);
        CHECK(g.vec3s[0].first == kLocLightDirection);
        CHECK(g.vec3s[0].second == std::array<float, 3>{0.0F, 1.0F, 0.0F});
        REQUIRE(g.clearColors.size() == 1);
        CHECK(g.clearColors[0] == std::array<float, 4>{1.0F, 1.0F, 1.0F, 1.0F});
        CHECK(g.vec3s[2].second == std::array<float, 3>{1.0F, 1.0F, 1.0F}); // fog = horizon
    }
    SECTION("two hundred submits of one mesh is one VAO bind") {
        s.renderer.beginFrame(800, 600, s.camera);
        for (int i = 0; i < 200; ++i) {
            s.renderer.submitMesh(s.a, math::translate(v3(static_cast<float>(i), 0, 0)));
        }
        const FrameStats stats = s.renderer.endFrame();
        CHECK(stats.submitted == 200);
        CHECK(stats.drawCalls == 200);
        CHECK(stats.vaoBinds == 1);
        CHECK(uploadsAt(kLocModel).size() == 200);
    }
}

// ------------------------------------------------------------------ M2.6: wireframe overlay
TEST_CASE("submitWireframe draws after the solids as lines with culling off, then restores",
          "[engine][renderer][assets]") {
    installFakeGl();
    Scene s = makeScene();

    s.renderer.beginFrame(1280, 720, s.camera);
    s.renderer.submitMesh(s.a, Mat4::identity());
    s.renderer.submitWireframe(s.b, math::translate(v3(1, 0, 0)));
    s.renderer.submitWireframe(s.b, math::translate(v3(2, 0, 0)));
    const FrameStats stats = s.renderer.endFrame();

    CHECK(stats.submitted == 1);
    CHECK(stats.wireframes == 2);
    CHECK(stats.drawCalls == 3);
    REQUIRE(g.draws.size() == 3);
    CHECK(g.draws[0].vao == s.a.vao()); // solids first
    CHECK(g.draws[1].vao == s.b.vao());
    CHECK(g.draws[2].vao == s.b.vao());

    // LINE mode and no culling only around the wireframe draws, both restored afterwards.
    const auto solidDraw = std::ranges::find(g.trace, "DrawElements " + std::to_string(s.a.vao()));
    const auto line = std::ranges::find(g.trace, "PolygonMode LINE");
    const auto cullOff = std::ranges::find(g.trace, "Disable " + std::to_string(GL_CULL_FACE));
    const auto wireDraw = std::ranges::find(g.trace, "DrawElements " + std::to_string(s.b.vao()));
    const auto fill = std::ranges::find(g.trace, "PolygonMode FILL");
    REQUIRE(line != g.trace.end());
    REQUIRE(fill != g.trace.end());
    REQUIRE(cullOff != g.trace.end());
    CHECK(solidDraw < line);
    CHECK(line < wireDraw);
    CHECK(cullOff < wireDraw);
    CHECK(wireDraw < fill);
    CHECK(g.enabled.contains(GL_CULL_FACE)); // re-enabled for the next frame
    // The overlay is an x-ray: colliders inside solid geometry (the player's skinned box) must
    // still show, so depth testing is off for the lines. It stays off to the frame's end, and
    // the next beginFrame turns it back on.
    // The frame's first Disable(GL_DEPTH_TEST) is the sky's, before the solids: this is the
    // next one, after the solid draw.
    const auto depthOff =
        std::find(solidDraw, g.trace.end(), "Disable " + std::to_string(GL_DEPTH_TEST));
    REQUIRE(depthOff != g.trace.end());
    CHECK(depthOff < wireDraw);
    CHECK_FALSE(g.enabled.contains(GL_DEPTH_TEST));
    CHECK(g.boundVao == 0); // no VAO left bound for the next frame

    SECTION("the wireframe list is per frame too") {
        s.renderer.beginFrame(1280, 720, s.camera);
        const FrameStats next = s.renderer.endFrame();
        CHECK(next.wireframes == 0);
        CHECK(next.drawCalls == 0);
    }
    SECTION("uModelMatrix is uploaded for wireframes as for solids") {
        CHECK(uploadsAt(kLocModel).size() == 3);
    }
}

// ------------------------------------------------------------------ M3.7b: brightness zones
namespace {

std::vector<int> intsAt(GLint location) {
    std::vector<int> out;
    for (const auto& [loc, v] : g.ints) {
        if (loc == location) {
            out.push_back(v);
        }
    }
    return out;
}

// Every vec3 array uploaded to `location` this frame, in call order.
std::vector<std::vector<std::array<float, 3>>> vec3UploadsAt(GLint location) {
    std::vector<std::vector<std::array<float, 3>>> out;
    for (const auto& [loc, values] : g.vec3Arrays) {
        if (loc == location) {
            out.push_back(values);
        }
    }
    return out;
}

// The first vec3 array uploaded to `location`; empty when there was none.
std::vector<std::array<float, 3>> vec3UploadAt(GLint location) {
    const auto uploads = vec3UploadsAt(location);
    return uploads.empty() ? std::vector<std::array<float, 3>>{} : uploads.front();
}

// The first vec4 array uploaded to `location`; empty when there was none.
std::vector<std::array<float, 4>> vec4UploadAt(GLint location) {
    for (const auto& [loc, values] : g.vec4Arrays) {
        if (loc == location) {
            return values;
        }
    }
    return {};
}

} // namespace

TEST_CASE("setBrightnessZones feeds the vertex shader's zone array for the solids only",
          "[engine][renderer][assets]") {
    installFakeGl();
    Scene s = makeScene();
    STATIC_CHECK(Renderer::kMaxBrightnessZones == 16);
    STATIC_CHECK(Renderer::kBrightnessBlend == 4.0F);

    SECTION("no zones: an empty array and a count of 0 for every pass") {
        s.renderer.beginFrame(800, 600, s.camera);
        s.renderer.submitMesh(s.a, Mat4::identity());
        (void)s.renderer.endFrame();
        CHECK(vec3UploadAt(kLocBrightnessZones).empty());
        CHECK(intsAt(kLocBrightnessZoneCount) == std::vector<int>{0, 0});
    }
    SECTION("zones are packed (zStart, zEnd, value), counted before the solids, zeroed after") {
        const std::array<BrightnessZone, 2> zones{{
            {.zStart = -12.0F, .zEnd = 0.0F, .value = 1.0F},
            {.zStart = -24.0F, .zEnd = -12.0F, .value = 0.25F},
        }};
        s.renderer.setBrightnessZones(zones);
        s.renderer.beginFrame(800, 600, s.camera);
        s.renderer.submitMesh(s.a, Mat4::identity());
        s.renderer.submitWireframe(s.b, Mat4::identity());
        (void)s.renderer.endFrame();

        CHECK(vec3UploadAt(kLocBrightnessZones) ==
              std::vector<std::array<float, 3>>{{-12.0F, 0.0F, 1.0F}, {-24.0F, -12.0F, 0.25F}});
        CHECK(intsAt(kLocBrightnessZoneCount) == std::vector<int>{2, 0});

        // The 2 goes up after use() and before the solid draw; the 0 between the solid draw and
        // the wireframe draw, so the overlay sees no zones.
        const std::string countUpload = "Uniform1i " + std::to_string(kLocBrightnessZoneCount);
        const auto first = std::ranges::find(g.trace, countUpload);
        REQUIRE(first != g.trace.end());
        const auto second = std::find(first + 1, g.trace.end(), countUpload);
        REQUIRE(second != g.trace.end());
        const auto useAt = std::ranges::find(g.trace, "UseProgram");
        const auto solidDraw =
            std::ranges::find(g.trace, "DrawElements " + std::to_string(s.a.vao()));
        const auto wireDraw =
            std::ranges::find(g.trace, "DrawElements " + std::to_string(s.b.vao()));
        CHECK(useAt < first);
        CHECK(first < solidDraw);
        CHECK(solidDraw < second);
        CHECK(second < wireDraw);
    }
    SECTION("the zones persist until set again") {
        const std::array<BrightnessZone, 1> zones{
            {{.zStart = -12.0F, .zEnd = 0.0F, .value = 0.55F}}};
        s.renderer.setBrightnessZones(zones);
        for (int frame = 0; frame < 2; ++frame) {
            s.renderer.beginFrame(800, 600, s.camera);
            (void)s.renderer.endFrame();
        }
        REQUIRE(vec3UploadsAt(kLocBrightnessZones).size() == 2);
        CHECK(vec3UploadsAt(kLocBrightnessZones)[1] ==
              std::vector<std::array<float, 3>>{{-12.0F, 0.0F, 0.55F}});
        s.renderer.setBrightnessZones({});
        s.renderer.beginFrame(800, 600, s.camera);
        (void)s.renderer.endFrame();
        REQUIRE(vec3UploadsAt(kLocBrightnessZones).size() == 3);
        CHECK(vec3UploadsAt(kLocBrightnessZones)[2].empty());
    }
    SECTION("more than kMaxBrightnessZones: the first sixteen are kept") {
        std::array<BrightnessZone, Renderer::kMaxBrightnessZones + 1> zones{};
        for (std::size_t i = 0; i < zones.size(); ++i) {
            const float zEnd = -12.0F * static_cast<float>(i);
            zones[i] = {.zStart = zEnd - 12.0F, .zEnd = zEnd, .value = 1.0F};
        }
        s.renderer.setBrightnessZones(zones);
        s.renderer.beginFrame(800, 600, s.camera);
        (void)s.renderer.endFrame();
        const auto uploaded = vec3UploadAt(kLocBrightnessZones);
        REQUIRE(uploaded.size() == Renderer::kMaxBrightnessZones);
        CHECK(uploaded.front() == std::array<float, 3>{-12.0F, 0.0F, 1.0F});
        CHECK(uploaded.back() == std::array<float, 3>{-192.0F, -180.0F, 1.0F});
        CHECK(intsAt(kLocBrightnessZoneCount) == std::vector<int>{16, 0});
    }
}

// ------------------------------------------------------------------ M3.7c: point lights
TEST_CASE("setPointLights feeds the fragment shader's light arrays for the solids only",
          "[engine][renderer][assets]") {
    installFakeGl();
    Scene s = makeScene();
    STATIC_CHECK(Renderer::kMaxPointLights == 64);

    SECTION("no lights: empty arrays and a count of 0 for every pass") {
        s.renderer.beginFrame(800, 600, s.camera);
        s.renderer.submitMesh(s.a, Mat4::identity());
        (void)s.renderer.endFrame();
        CHECK(g.vec4Arrays.size() == 1);
        CHECK(vec4UploadAt(kLocPointLightPositions).empty());
        CHECK(vec3UploadAt(kLocPointLightColors).empty());
        CHECK(intsAt(kLocPointLightCount) == std::vector<int>{0, 0});
    }
    SECTION("positions carry the radius in w, colors go separately, count zeroed after solids") {
        const std::array<PointLight, 2> lights{{
            {.position = v3(1, 3, -5), .color = v3(0.6F, 0.5F, 0.4F), .radius = 5.0F},
            {.position = v3(-2, 2.5F, -9), .color = v3(0.1F, 0.2F, 0.3F), .radius = 1.5F},
        }};
        s.renderer.setPointLights(lights);
        s.renderer.beginFrame(800, 600, s.camera);
        s.renderer.submitMesh(s.a, Mat4::identity());
        s.renderer.submitWireframe(s.b, Mat4::identity());
        (void)s.renderer.endFrame();

        CHECK(vec4UploadAt(kLocPointLightPositions) ==
              std::vector<std::array<float, 4>>{{1.0F, 3.0F, -5.0F, 5.0F},
                                                {-2.0F, 2.5F, -9.0F, 1.5F}});
        CHECK(vec3UploadAt(kLocPointLightColors) ==
              std::vector<std::array<float, 3>>{{0.6F, 0.5F, 0.4F}, {0.1F, 0.2F, 0.3F}});
        CHECK(intsAt(kLocPointLightCount) == std::vector<int>{2, 0});

        const std::string countUpload = "Uniform1i " + std::to_string(kLocPointLightCount);
        const auto first = std::ranges::find(g.trace, countUpload);
        REQUIRE(first != g.trace.end());
        const auto second = std::find(first + 1, g.trace.end(), countUpload);
        REQUIRE(second != g.trace.end());
        const auto solidDraw =
            std::ranges::find(g.trace, "DrawElements " + std::to_string(s.a.vao()));
        const auto wireDraw =
            std::ranges::find(g.trace, "DrawElements " + std::to_string(s.b.vao()));
        CHECK(std::ranges::find(g.trace, "UseProgram") < first);
        CHECK(first < solidDraw);
        CHECK(solidDraw < second);
        CHECK(second < wireDraw);
    }
    SECTION("more than kMaxPointLights: the first sixty-four are kept") {
        std::array<PointLight, Renderer::kMaxPointLights + 1> lights{};
        for (std::size_t i = 0; i < lights.size(); ++i) {
            lights[i] = {
                .position = v3(0, 3, -static_cast<float>(i)), .color = v3(1, 1, 1), .radius = 5.0F};
        }
        s.renderer.setPointLights(lights);
        s.renderer.beginFrame(800, 600, s.camera);
        (void)s.renderer.endFrame();
        const auto positions = vec4UploadAt(kLocPointLightPositions);
        REQUIRE(positions.size() == Renderer::kMaxPointLights);
        CHECK(positions.front() == std::array<float, 4>{0.0F, 3.0F, 0.0F, 5.0F});
        CHECK(positions.back() == std::array<float, 4>{0.0F, 3.0F, -63.0F, 5.0F});
        CHECK(vec3UploadAt(kLocPointLightColors).size() == Renderer::kMaxPointLights);
        CHECK(intsAt(kLocPointLightCount) == std::vector<int>{64, 0});
    }
}
