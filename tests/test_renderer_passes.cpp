// engine::Renderer, the passes around the lists: the sky that opens the frame (M4.11), the
// blended tail of each mesh after every opaque part (M4.12), and the off-screen target with the
// post pass that brings it to the window, its settings and post.frag's text (M4.6). Every frame
// goes through support/renderer_fake.hpp with the real assets/ copy. The frame and its lists are
// in test_renderer.cpp, the interface in test_renderer_ui.cpp.

#include "engine/data/mesh_data.hpp"
#include "engine/gpu/mesh.hpp"
#include "engine/math/mat4.hpp"
#include "engine/math/transform.hpp"
#include "engine/math/vec.hpp"
#include "engine/render/camera.hpp"
#include "engine/render/passes/object_pass.hpp"
#include "engine/render/passes/post_pass.hpp"
#include "engine/render/passes/sky_pass.hpp"
#include "engine/render/passes/texture_units.hpp"
#include "engine/render/passes/ui_pass.hpp"
#include "engine/render/renderer.hpp"
#include "engine/render/scene.hpp"
#include "platform/fs/fs.hpp"
#include "support/capture_stderr.hpp"
#include "support/renderer_fake.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using engine::Camera;
using engine::FrameStats;
using engine::Mesh;
using engine::MeshData;
using engine::Renderer;
using math::Mat4;
using math::Vec3;
using rendererfake::approxEq;
using rendererfake::clearRecording;
using rendererfake::DrawCall;
using rendererfake::g;
using rendererfake::installFakeGl;
using rendererfake::kLocContrast;
using rendererfake::kLocDepth;
using rendererfake::kLocFar;
using rendererfake::kLocFogColor;
using rendererfake::kLocFogEnd;
using rendererfake::kLocFogStart;
using rendererfake::kLocInverseViewProjection;
using rendererfake::kLocModel;
using rendererfake::kLocNear;
using rendererfake::kLocNormal;
using rendererfake::kLocOutlineEnd;
using rendererfake::kLocOutlineStart;
using rendererfake::kLocOutlineStrength;
using rendererfake::kLocSaturation;
using rendererfake::kLocScene;
using rendererfake::kLocSkyGround;
using rendererfake::kLocSkyHorizon;
using rendererfake::kLocSkyZenith;
using rendererfake::kLocTint;
using rendererfake::kLocViewProjection;
using rendererfake::kLocVignette;
using rendererfake::listVaoBinds;
using rendererfake::makeScene;
using rendererfake::PostUpload;
using rendererfake::Scene;
using rendererfake::SkyDraw;
using rendererfake::triangle;
using rendererfake::uploadsAt;
using rendererfake::v3;

namespace {

// ------------------------------------------------------------------ helpers
// `opaque` then `blended` triangles in one index buffer, as parseObj leaves a mesh with faces
// after `usemtl glass` (M4.12).
MeshData glazed(std::uint32_t opaque, std::uint32_t blended) {
    MeshData data = triangle(opaque + blended);
    data.blendedIndexCount = std::size_t{3} * blended;
    return data;
}

} // namespace

// ------------------------------------------------------------------ M4.11: the sky pass
TEST_CASE("endFrame opens with the sky: one triangle, its own program, depth test off",
          "[engine][renderer][assets]") {
    installFakeGl();
    Scene s = makeScene();
    const engine::Sky sky{
        .zenith = v3(0.2F, 0.45F, 0.85F),
        .horizon = v3(0.7F, 0.85F, 0.95F),
        .ground = v3(0.45F, 0.48F, 0.5F),
    };
    s.camera.position = v3(0.0F, 2.5F, 4.5F);
    s.camera.target = v3(0.0F, 1.1F, -8.0F);
    s.renderer.setAtmosphere({.sky = sky});
    s.renderer.beginFrame(1600, 900, s.camera);
    s.renderer.submitMesh(s.a, Mat4::identity());
    s.renderer.submitWireframe(s.b, Mat4::identity());
    const FrameStats stats = s.renderer.endFrame();

    SECTION("one DrawArrays of three vertices, on a mesh of the renderer's own") {
        REQUIRE(g.skyDraws.size() == 1);
        const SkyDraw& draw = g.skyDraws.front();
        CHECK(draw.mode == GL_TRIANGLES);
        CHECK(draw.first == 0);
        CHECK(draw.count == 3);
        CHECK(draw.vao != 0);
        CHECK(draw.vao != s.a.vao());
        CHECK(draw.vao != s.b.vao());
        CHECK_FALSE(draw.depthTest); // behind everything by being first, not by its depth
        CHECK(g.enabled.contains(GL_CULL_FACE));
        // The sky is not one of the lists: the counters are what was submitted.
        CHECK(stats.drawCalls == 2);
        CHECK(stats.vaoBinds == 2);
        CHECK(g.draws.size() == 2);
    }
    SECTION("the order: depth off, sky program, its uniforms, the draw, depth on, the scene") {
        const auto at = [](const std::string& entry) { return std::ranges::find(g.trace, entry); };
        // By reference: MSVC's checked iterators are not cheap to copy, and clang-tidy says so.
        const auto after = [](const auto& from, const std::string& entry) {
            return std::find(from + 1, g.trace.end(), entry);
        };
        const auto depthOff = at("Disable " + std::to_string(GL_DEPTH_TEST));
        const auto skyUse = at("UseProgram");
        const auto inverse = at("UniformMatrix4fv " + std::to_string(kLocInverseViewProjection));
        const auto horizon = at("Uniform3f " + std::to_string(kLocSkyHorizon));
        const auto skyDraw = at("DrawArrays " + std::to_string(g.skyDraws.front().vao));
        const auto depthOn = after(skyDraw, "Enable " + std::to_string(GL_DEPTH_TEST));
        const auto objectsUse = after(skyUse, "UseProgram");
        const auto firstListDraw = at("DrawElements " + std::to_string(s.a.vao()));
        for (const auto& it :
             {depthOff, skyUse, inverse, horizon, skyDraw, depthOn, objectsUse, firstListDraw}) {
            REQUIRE(it != g.trace.end());
        }
        CHECK(depthOff < skyDraw);
        CHECK(skyUse < inverse);
        CHECK(skyUse < horizon);
        CHECK(inverse < skyDraw);
        CHECK(horizon < skyDraw);
        CHECK(skyDraw < depthOn);
        CHECK(depthOn < firstListDraw); // the solids are depth-tested again
        CHECK(skyDraw < objectsUse);
        CHECK(objectsUse < firstListDraw);
        // Four programs, each current for its own pass.
        REQUIRE(g.livePrograms.size() == 4);
        CHECK(g.livePrograms.contains(g.skyDraws.front().program));
        CHECK(g.currentProgram != g.skyDraws.front().program); // the interface's was last
    }
    SECTION("the three colors are the sky's, each uploaded once") {
        REQUIRE(g.skyColors.size() == 3);
        const auto colorAt = [](GLint location) {
            const auto it = std::ranges::find_if(
                g.skyColors, [location](const auto& v) { return v.first == location; });
            REQUIRE(it != g.skyColors.end());
            return it->second;
        };
        CHECK(colorAt(kLocSkyZenith) == std::array<float, 3>{0.2F, 0.45F, 0.85F});
        CHECK(colorAt(kLocSkyHorizon) == std::array<float, 3>{0.7F, 0.85F, 0.95F});
        CHECK(colorAt(kLocSkyGround) == std::array<float, 3>{0.45F, 0.48F, 0.5F});
    }
    SECTION("uInverseViewProjectionMatrix undoes the frame's view-projection") {
        const std::vector<Mat4> inverses = uploadsAt(kLocInverseViewProjection);
        REQUIRE(inverses.size() == 1);
        const Mat4 viewProjection = s.camera.viewProjection(1600.0F / 900.0F);
        CHECK(approxEq(Mat4::identity(), (viewProjection * inverses[0]).m, 1e-3F));
        // The same matrix the objects program got: sky and scene share one camera.
        CHECK(approxEq(viewProjection, uploadsAt(kLocViewProjection)[0].m));

        // What sky.vert does with it: a screen corner on the far plane minus the same corner on
        // the near plane is the view direction through it. Through the center that is the
        // camera's own forward.
        const auto unproject = [&](float x, float y, float z) {
            const math::Vec4 world = inverses[0] * math::Vec4(x, y, z, 1.0F);
            return v3(world.x / world.w, world.y / world.w, world.z / world.w);
        };
        const Vec3 ray =
            math::normalize(unproject(0.0F, 0.0F, 1.0F) - unproject(0.0F, 0.0F, -1.0F));
        const Vec3 forward = math::normalize(s.camera.target - s.camera.position);
        CHECK(std::fabs(ray.x - forward.x) < 1e-3F);
        CHECK(std::fabs(ray.y - forward.y) < 1e-3F);
        CHECK(std::fabs(ray.z - forward.z) < 1e-3F);
        // The top of the screen looks higher than the bottom, the right further right.
        const Vec3 top =
            math::normalize(unproject(0.0F, 1.0F, 1.0F) - unproject(0.0F, 1.0F, -1.0F));
        const Vec3 bottom =
            math::normalize(unproject(0.0F, -1.0F, 1.0F) - unproject(0.0F, -1.0F, -1.0F));
        const Vec3 right =
            math::normalize(unproject(1.0F, 0.0F, 1.0F) - unproject(1.0F, 0.0F, -1.0F));
        CHECK(top.y > forward.y);
        CHECK(bottom.y < forward.y);
        CHECK(right.x > forward.x);
    }
    SECTION("the fog and the clear color are the horizon: far geometry melts into the sky") {
        const auto fog =
            std::ranges::find_if(g.vec3s, [](const auto& v) { return v.first == kLocFogColor; });
        REQUIRE(fog != g.vec3s.end());
        CHECK(fog->second == std::array<float, 3>{0.7F, 0.85F, 0.95F});
        s.renderer.beginFrame(1600, 900, s.camera);
        REQUIRE_FALSE(g.clearColors.empty());
        CHECK(g.clearColors.back() == std::array<float, 4>{0.7F, 0.85F, 0.95F, 1.0F});
    }
    SECTION("the sky is read every frame, and is drawn on an empty frame too") {
        s.renderer.setAtmosphere(
            {.sky = {.zenith = v3(0, 0, 0.1F), .horizon = v3(0.1F, 0, 0), .ground = v3(0, 0, 0)}});
        g.skyColors.clear();
        s.renderer.beginFrame(1600, 900, s.camera);
        const FrameStats empty = s.renderer.endFrame();
        CHECK(empty.drawCalls == 0);
        CHECK(g.skyDraws.size() == 2);
        REQUIRE(g.skyColors.size() == 3);
        const auto horizon = std::ranges::find_if(
            g.skyColors, [](const auto& v) { return v.first == kLocSkyHorizon; });
        REQUIRE(horizon != g.skyColors.end());
        CHECK(horizon->second == std::array<float, 3>{0.1F, 0.0F, 0.0F});
    }
    SECTION("a minimised window draws no sky: no inverse of a degenerate projection goes up") {
        g.mat4s.clear();
        g.skyDraws.clear();
        s.renderer.beginFrame(0, 0, s.camera);
        (void)s.renderer.endFrame();
        CHECK(uploadsAt(kLocInverseViewProjection).empty());
        CHECK(g.skyDraws.empty());
    }
}

// ------------------------------------------------------------------ M4.12: the glass pass
TEST_CASE("endFrame draws each mesh's blended tail after every opaque part, blending on",
          "[engine][renderer][assets]") {
    installFakeGl();
    Scene s = makeScene();
    // Created after s.a and s.b, so its VAO sorts last: two opaque triangles, one of glass.
    const Mesh wall(glazed(2, 1));
    const Mesh pane(glazed(0, 2)); // nothing but glass
    clearRecording();
    const std::size_t indexSize = sizeof(std::uint32_t);

    SECTION("a mesh with a tail is drawn twice: its front, then the tail from its byte offset") {
        s.renderer.beginFrame(1280, 720, s.camera);
        s.renderer.submitMesh(wall, Mat4::identity());
        s.renderer.submitMesh(s.a, Mat4::identity());
        const FrameStats stats = s.renderer.endFrame();

        CHECK(stats.submitted == 2);
        CHECK(stats.drawCalls == 3);
        CHECK(stats.blendedDraws == 1);
        REQUIRE(g.draws.size() == 3);

        // Opaque pass, sorted by VAO: the plain triangle, then the wall's first six indices.
        CHECK(g.draws[0].vao == s.a.vao());
        CHECK(g.draws[0].count == 3);
        CHECK(g.draws[1].vao == wall.vao());
        CHECK(g.draws[1].count == 6);
        for (std::size_t i = 0; i < 2; ++i) {
            CHECK(g.draws[i].offset == 0);
            CHECK_FALSE(g.draws[i].blend);
            CHECK(g.draws[i].depthMask);
        }

        // Glass pass: the wall's last three indices. The offset is in bytes, not in indices.
        const DrawCall& glass = g.draws[2];
        CHECK(glass.vao == wall.vao());
        CHECK(glass.count == 3);
        CHECK(glass.offset == 6 * indexSize);
        CHECK(glass.mode == GL_TRIANGLES);
        CHECK(glass.type == GL_UNSIGNED_INT);
        CHECK(glass.blend);
        CHECK_FALSE(glass.depthMask); // tested against the scene, never written: panes do not
        CHECK(glass.depthTest);       // hide each other, a pillar in front still hides them
        CHECK(glass.cullFace);        // one face of the thin box, not two layers
        CHECK(g.blendSource == GL_SRC_ALPHA);
        CHECK(g.blendDestination == GL_ONE_MINUS_SRC_ALPHA);
    }

    SECTION("every opaque part comes before any tail, whatever the VAO order") {
        const Mesh late(triangle(1)); // opaque, and its VAO sorts after both glazed meshes
        clearRecording();
        s.renderer.beginFrame(1280, 720, s.camera);
        s.renderer.submitMesh(late, Mat4::identity());
        s.renderer.submitMesh(pane, Mat4::identity());
        s.renderer.submitMesh(wall, Mat4::identity());
        s.renderer.submitMesh(wall, math::translate(v3(0, 0, -5)));
        const FrameStats stats = s.renderer.endFrame();

        CHECK(stats.drawCalls == 6); // wall, wall, late; then wall, wall, pane
        CHECK(stats.blendedDraws == 3);
        REQUIRE(g.draws.size() == 6);
        CHECK(std::ranges::is_partitioned(g.draws, [](const DrawCall& d) { return !d.blend; }));
        for (const DrawCall& d : g.draws) {
            CHECK(d.depthMask != d.blend);
        }
    }

    SECTION("a mesh of glass only is skipped by the opaque pass and drawn from offset 0") {
        s.renderer.beginFrame(1280, 720, s.camera);
        s.renderer.submitMesh(pane, Mat4::identity());
        const FrameStats stats = s.renderer.endFrame();

        CHECK(stats.drawCalls == 1);
        CHECK(stats.blendedDraws == 1);
        REQUIRE(g.draws.size() == 1);
        CHECK(g.draws[0].count == 6);
        CHECK(g.draws[0].offset == 0);
        CHECK(g.draws[0].blend);
    }

    SECTION("a mesh without a tail costs the glass pass nothing: no bind, no uniform, no draw") {
        s.renderer.beginFrame(1280, 720, s.camera);
        s.renderer.submitMesh(s.b, Mat4::identity());
        s.renderer.submitMesh(s.a, Mat4::identity());
        s.renderer.submitMesh(wall, Mat4::identity());
        const FrameStats stats = s.renderer.endFrame();

        CHECK(stats.drawCalls == 4);
        CHECK(stats.blendedDraws == 1);
        // The wall sorts last, so it is still bound when the glass pass reaches it; the two plain
        // meshes it skips on the way are not bound again.
        CHECK(stats.vaoBinds == 3);
        CHECK(listVaoBinds() == std::vector<GLuint>{s.a.vao(), s.b.vao(), wall.vao()});
        // One model and one normal matrix per draw, none for a skipped item.
        CHECK(uploadsAt(kLocModel).size() == 4);
        CHECK(uploadsAt(kLocNormal).size() == 4);
    }

    SECTION("with no glass submitted the frame draws as before") {
        s.renderer.beginFrame(1280, 720, s.camera);
        s.renderer.submitMesh(s.a, Mat4::identity());
        s.renderer.submitMesh(s.b, Mat4::identity());
        const FrameStats stats = s.renderer.endFrame();

        CHECK(stats.drawCalls == 2);
        CHECK(stats.blendedDraws == 0);
        REQUIRE(g.draws.size() == 2);
        for (const DrawCall& d : g.draws) {
            CHECK_FALSE(d.blend);
            CHECK(d.depthMask);
            CHECK(d.offset == 0);
        }
    }

    SECTION("a wireframe draws the whole mesh, tail included, unblended") {
        s.renderer.beginFrame(1280, 720, s.camera);
        s.renderer.submitWireframe(wall, Mat4::identity());
        const FrameStats stats = s.renderer.endFrame();

        CHECK(stats.drawCalls == 1);
        CHECK(stats.blendedDraws == 0);
        REQUIRE(g.draws.size() == 1);
        for (const DrawCall& d : g.draws) {
            CHECK(d.count == wall.indexCount());
            CHECK(d.count == 9);
            CHECK(d.offset == 0);
            CHECK_FALSE(d.blend);
            CHECK_FALSE(d.depthTest); // nothing is tested or written: the mask does not matter
        }
    }

    SECTION("the pass leaves no state behind: blending off, depth writes on, for the next clear") {
        for (int frame = 0; frame < 3; ++frame) {
            s.renderer.beginFrame(1280, 720, s.camera);
            s.renderer.submitMesh(wall, Mat4::identity());
            s.renderer.submitWireframe(s.a, Mat4::identity());
            s.renderer.endFrame();
            CHECK_FALSE(g.enabled.contains(GL_BLEND));
            CHECK(g.depthMask);
        }
        // glClear obeys the depth mask: left off, no frame after the first clears its depth.
        CHECK(g.clears.size() == 3);
        CHECK(g.clearsWithDepthMaskOff == 0);
        // Per frame: the wall's front, its tail, the wireframe. Only the tail blends.
        REQUIRE(g.draws.size() == 9);
        for (std::size_t i = 0; i < g.draws.size(); ++i) {
            CHECK(g.draws[i].blend == (i % 3 == 1));
        }
    }
}

// ------------------------------------------------------------------ M4.6: the post pass
TEST_CASE("The scene goes into an off-screen target and reaches the window through the post pass",
          "[engine][renderer][assets]") {
    installFakeGl();
    Scene s = makeScene();
    REQUIRE(g.liveFramebuffers.empty()); // made by the first beginFrame, at its size

    s.renderer.beginFrame(1600, 900, s.camera);
    s.renderer.submitMesh(s.a, Mat4::identity());
    s.renderer.submitWireframe(s.b, Mat4::identity());
    const FrameStats stats = s.renderer.endFrame();
    REQUIRE(g.liveFramebuffers.size() == 1);
    const GLuint target = *g.liveFramebuffers.begin();
    REQUIRE(g.draws.size() == 2); // the lit mesh, the wireframe
    REQUIRE(g.skyDraws.size() == 1);
    REQUIRE(g.postDraws.size() == 1);

    SECTION("the clear, the sky and the lit list go to the target") {
        REQUIRE(g.clearFramebuffers.size() == 1);
        CHECK(g.clearFramebuffers.front() == target); // or last frame's depth is still in it
        CHECK(g.skyDraws.front().framebuffer == target);
        CHECK(g.draws[0].framebuffer == target);
        CHECK(g.draws[0].vao == s.a.vao());
    }
    SECTION("the post pass is one triangle onto the window, with its own program") {
        const SkyDraw& post = g.postDraws.front();
        CHECK(post.framebuffer == 0);
        CHECK(post.mode == GL_TRIANGLES);
        CHECK(post.first == 0);
        CHECK(post.count == 3);
        // The renderer's own full-screen triangle, bound for the draw: in a core profile a
        // DrawArrays with no VAO draws nothing.
        CHECK(post.vao != 0);
        CHECK(post.vao == g.skyDraws.front().vao);
        // A third program: not the sky's and not the one the meshes are drawn with.
        CHECK(g.livePrograms.contains(post.program));
        CHECK(post.program != g.skyDraws.front().program);
        CHECK(post.program != g.draws[0].program);
        // The window's depth buffer is never cleared any more: the pass must not be tested
        // against it. And the picture replaces what is there, it is not blended over it.
        CHECK_FALSE(post.depthTest);
        CHECK_FALSE(post.blend);
    }
    SECTION("the post shader samples the scene's color texture on a unit of its own") {
        // Units 0 and 1 are the palette and the mask, and the wireframes still need them
        // afterwards.
        const auto sampler = std::ranges::find_if(
            g.ints, [](const auto& upload) { return upload.first == kLocScene; });
        REQUIRE(sampler != g.ints.end());
        CHECK(sampler->second >= 2);
        const GLenum unit = GL_TEXTURE0 + static_cast<GLenum>(sampler->second);
        const auto bind = std::ranges::find_if(g.textureBinds.rbegin(), g.textureBinds.rend(),
                                               [unit](const auto& b) { return b.first == unit; });
        REQUIRE(bind != g.textureBinds.rend());
        CHECK(g.liveTextures.contains(bind->second));
        // Not one of the two the meshes use: what the palette and mask units hold at the end.
        for (const GLenum meshUnit : {GLenum{GL_TEXTURE0}, GLenum{GL_TEXTURE1}}) {
            const auto held =
                std::ranges::find_if(g.textureBinds.rbegin(), g.textureBinds.rend(),
                                     [meshUnit](const auto& b) { return b.first == meshUnit; });
            REQUIRE(held != g.textureBinds.rend());
            CHECK(held->second != bind->second);
        }
        // The palette, the mask, the skyline, the two atlases, and the target's color, depth
        // and normals.
        CHECK(g.liveTextures.size() == 8);
    }
    SECTION("the post shader reads the scene's depth texture on a fourth unit (M4.6c)") {
        const auto unitOf = [](GLint location) {
            const auto sampler = std::ranges::find_if(
                g.ints, [location](const auto& upload) { return upload.first == location; });
            REQUIRE(sampler != g.ints.end());
            return sampler->second;
        };
        // A sampler left alone reads unit 0, the palette: the outline would be drawn from the
        // palette's red channel.
        const int depthUnit = unitOf(kLocDepth);
        CHECK(depthUnit >= 2);
        CHECK(depthUnit != unitOf(kLocScene));
        const auto heldBy = [](int unit) {
            const GLenum glUnit = GL_TEXTURE0 + static_cast<GLenum>(unit);
            const auto bind =
                std::ranges::find_if(g.textureBinds.rbegin(), g.textureBinds.rend(),
                                     [glUnit](const auto& b) { return b.first == glUnit; });
            REQUIRE(bind != g.textureBinds.rend());
            return bind->second;
        };
        // Each sampler's unit holds the target's own texture of that kind when the frame ends.
        const GLuint depthTexture = heldBy(depthUnit);
        const GLuint sceneTexture = heldBy(unitOf(kLocScene));
        CHECK(g.liveTextures.contains(depthTexture));
        CHECK(depthTexture != sceneTexture);
        REQUIRE(g.textureFormats.contains(depthTexture));
        REQUIRE(g.textureFormats.contains(sceneTexture));
        CHECK(g.textureFormats.at(depthTexture) == GL_DEPTH_COMPONENT24);
        CHECK(g.textureFormats.at(sceneTexture) == GL_RGBA8);
        // The palette and the mask keep their units for the wireframes.
        CHECK(g.textureFormats.at(heldBy(0)) != GL_DEPTH_COMPONENT24);
        CHECK(g.textureFormats.at(heldBy(1)) != GL_DEPTH_COMPONENT24);
    }
    SECTION("the overlay is drawn onto the window after it, by the objects program") {
        CHECK(g.draws[1].framebuffer == 0);
        CHECK(g.draws[1].vao == s.b.vao());
        CHECK(g.draws[1].program == g.draws[0].program); // not the post program
        CHECK_FALSE(g.draws[1].depthTest);
        CHECK_FALSE(g.draws[1].blend);
    }
    SECTION("the order: target, clear, sky, lit list, window, post triangle, overlay") {
        const auto at = [](const std::string& entry) { return std::ranges::find(g.trace, entry); };
        const auto after = [](const auto& from, const std::string& entry) {
            return std::find(from + 1, g.trace.end(), entry);
        };
        const std::string triangle = "DrawArrays " + std::to_string(g.skyDraws.front().vao);
        const auto bindTarget = at("BindFramebuffer " + std::to_string(target));
        const auto clear = at("Clear");
        const auto sky = at(triangle);
        const auto lit = at("DrawElements " + std::to_string(s.a.vao()));
        const auto bindWindow = after(lit, "BindFramebuffer 0");
        const auto post = after(sky, triangle);
        const auto overlay = at("DrawElements " + std::to_string(s.b.vao()));
        for (const auto& it : {bindTarget, clear, sky, lit, bindWindow, post, overlay}) {
            REQUIRE(it != g.trace.end());
        }
        CHECK(bindTarget < clear);
        CHECK(clear < sky);
        CHECK(sky < lit);
        CHECK(lit < bindWindow);
        CHECK(bindWindow < post);
        CHECK(post < overlay);
    }
    SECTION("the frame ends on the window, with the counters of the lists only") {
        CHECK(g.boundFramebuffer == 0);
        CHECK(stats.drawCalls == 2); // neither full-screen triangle is one of the lists
        CHECK(stats.submitted == 1);
        CHECK(stats.wireframes == 1);
        CHECK(stats.uiQuads == 0);
        // Depth writes are on for the next clear; the test itself comes back with beginFrame.
        CHECK(g.depthMask);
        CHECK_FALSE(g.enabled.contains(GL_DEPTH_TEST));
        CHECK_FALSE(g.enabled.contains(GL_BLEND));
    }
    SECTION("an overlay that shares the last lit mesh still gets its VAO bound") {
        // drawList skips a bind when the VAO is the one it bound last. The post pass binds the
        // triangle behind its back, so the cache must not survive it.
        clearRecording();
        s.renderer.beginFrame(1600, 900, s.camera);
        s.renderer.submitMesh(s.a, Mat4::identity());
        s.renderer.submitWireframe(s.a, Mat4::identity());
        (void)s.renderer.endFrame();
        REQUIRE(g.draws.size() == 2);
        CHECK(g.draws[0].vao == s.a.vao());
        CHECK(g.draws[1].vao == s.a.vao()); // not the full-screen triangle
        CHECK(g.draws[1].framebuffer == 0);
    }
}

TEST_CASE("The off-screen target follows the framebuffer size", "[engine][renderer][assets]") {
    installFakeGl();
    Scene s = makeScene();
    const auto frame = [&](int width, int height) {
        s.renderer.beginFrame(width, height, s.camera);
        s.renderer.submitMesh(s.a, Mat4::identity());
        return s.renderer.endFrame();
    };

    (void)frame(1600, 900);
    REQUIRE(g.liveFramebuffers.size() == 1);
    const GLuint first = *g.liveFramebuffers.begin();
    const std::set<GLuint> firstTextures = g.liveTextures;
    REQUIRE(firstTextures.size() == 8); // five of the passes' own, three of the target's

    SECTION("frames of one size share one target") {
        for (int i = 0; i < 5; ++i) {
            (void)frame(1600, 900);
        }
        CHECK(g.liveFramebuffers == std::set<GLuint>{first});
        CHECK(g.liveTextures == firstTextures);
    }
    SECTION("a new size makes a new target and releases the old one") {
        // A resize, or the window moving to a display with another pixel density.
        (void)frame(3200, 1800);
        REQUIRE(g.liveFramebuffers.size() == 1);
        CHECK(*g.liveFramebuffers.begin() != first);
        CHECK(g.liveTextures.size() == 8); // three new ones for the three released
        CHECK(g.liveTextures != firstTextures);
        // And the scene of that frame went into the new one.
        CHECK(g.draws.back().framebuffer == *g.liveFramebuffers.begin());
        CHECK(g.clearFramebuffers.back() == *g.liveFramebuffers.begin());
    }
    SECTION("a 0 x 0 frame draws nothing, prints nothing, and the next frame is whole") {
        clearRecording();
        const CaptureStderr err;
        for (int i = 0; i < 3; ++i) {
            const FrameStats minimised = frame(0, 0);
            CHECK(minimised.drawCalls == 0);
            CHECK(minimised.submitted == 1); // counted, never drawn, and gone by the next frame
        }
        CHECK(g.draws.empty());
        CHECK(g.skyDraws.empty());
        CHECK(g.postDraws.empty());
        CHECK(g.liveFramebuffers.empty()); // no target of no size
        CHECK(err.str().empty());          // a minimised window is not an error
        CHECK(g.boundFramebuffer == 0);

        const FrameStats restored = frame(1600, 900);
        CHECK(restored.submitted == 1); // the three skipped submits did not pile up
        CHECK(restored.drawCalls == 1);
        CHECK(g.draws.size() == 1);
        CHECK(g.postDraws.size() == 1);
        CHECK(g.liveFramebuffers.size() == 1);
    }
    SECTION("destroying the renderer releases the target with everything else") {
        {
            Scene other = makeScene();
            other.renderer.beginFrame(800, 600, other.camera);
            (void)other.renderer.endFrame();
            CHECK(g.liveFramebuffers.size() == 2);
        }
        CHECK(g.liveFramebuffers == std::set<GLuint>{first});
    }
}

// ------------------------------------------------------------------ M4.6f: crease lines
TEST_CASE("The target keeps each pixel's normal, and the post pass reads it on its own unit",
          "[engine][renderer][assets]") {
    installFakeGl();
    Scene s = makeScene();
    s.renderer.beginFrame(1600, 900, s.camera);
    s.renderer.submitMesh(s.a, Mat4::identity());
    (void)s.renderer.endFrame();
    REQUIRE(g.liveFramebuffers.size() == 1);
    const GLuint target = *g.liveFramebuffers.begin();

    SECTION("the target sends a shader's two outputs to its two color textures") {
        REQUIRE(g.drawBuffers.contains(target));
        CHECK(g.drawBuffers.at(target) ==
              std::vector<GLenum>{GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1});
        CHECK_FALSE(g.drawBuffers.contains(0)); // the window draws to its one buffer, as ever
    }
    SECTION("uNormal names kSceneNormalTextureUnit, a unit no other sampler of the frame has") {
        const auto unitOf = [](GLint location) {
            const auto sampler = std::ranges::find_if(
                g.ints, [location](const auto& upload) { return upload.first == location; });
            REQUIRE(sampler != g.ints.end());
            return sampler->second;
        };
        const int normalUnit = unitOf(uniforms::kLocSceneNormal);
        CHECK(normalUnit == engine::kSceneNormalTextureUnit);
        CHECK(normalUnit != unitOf(kLocScene));
        CHECK(normalUnit != unitOf(kLocDepth));
        // What each sampler's unit holds when the frame ends: the target's own texture of that
        // kind. (Its textures are also bound once when it is made, on whichever unit was active.)
        const auto heldBy = [](int unit) {
            const GLenum glUnit = GL_TEXTURE0 + static_cast<GLenum>(unit);
            const auto bind =
                std::ranges::find_if(g.textureBinds.rbegin(), g.textureBinds.rend(),
                                     [glUnit](const auto& b) { return b.first == glUnit; });
            REQUIRE(bind != g.textureBinds.rend());
            return bind->second;
        };
        const GLuint normals = heldBy(normalUnit);
        CHECK(g.liveTextures.contains(normals));
        CHECK(normals != heldBy(unitOf(kLocScene)));
        CHECK(normals != heldBy(unitOf(kLocDepth)));
        REQUIRE(g.textureFormats.contains(normals));
        CHECK(g.textureFormats.at(normals) == GL_RGBA8);
    }
    SECTION("the choice of buffers is made once, with the target: not again every frame") {
        const auto calls = [] {
            return std::ranges::count_if(
                g.trace, [](const std::string& entry) { return entry.starts_with("DrawBuffers"); });
        };
        const auto first = calls();
        for (int i = 0; i < 4; ++i) {
            s.renderer.beginFrame(1600, 900, s.camera);
            s.renderer.submitMesh(s.a, Mat4::identity());
            (void)s.renderer.endFrame();
        }
        CHECK(calls() == first);
    }
}

TEST_CASE("The shaders that draw into the target write a normal beside the color",
          "[engine][renderer][assets]") {
    const fs::path root = platform::fs::assetRoot();
    const auto textOf = [&](const char* name) {
        std::ifstream in(root / "shaders" / name);
        return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    };
    const auto has = [](const std::string& text, std::string_view needle) {
        return text.find(needle) != std::string::npos;
    };

    SECTION("objects.frag: two outputs by location, the normal packed, its alpha 0") {
        const std::string frag = textOf("objects.frag");
        REQUIRE_FALSE(frag.empty());
        CHECK(has(frag, "layout(location = 0) out vec4 fragColor;"));
        CHECK(has(frag, "layout(location = 1) out vec4 fragNormal;"));
        // Alpha 0: the blended glass draws then leave the normal under them as it is.
        CHECK(has(frag, "fragNormal = vec4(normal * 0.5 + 0.5, 0.0);"));
    }
    SECTION("sky.frag: the same two outputs, and no surface where there is only sky") {
        const std::string frag = textOf("sky.frag");
        REQUIRE_FALSE(frag.empty());
        CHECK(has(frag, "layout(location = 0) out vec4 fragColor;"));
        CHECK(has(frag, "layout(location = 1) out vec4 fragNormal;"));
        CHECK(has(frag, "fragNormal = vec4(0.5, 0.5, 0.5, 0.0);")); // the zero vector, packed
    }
    SECTION("post.frag reads them, and the crease line follows the outline's strength") {
        const std::string frag = textOf("post.frag");
        REQUIRE_FALSE(frag.empty());
        CHECK(has(frag, "uniform sampler2D uNormal;"));
        // Strength 0 is the inspect mode and the default: no crease line either.
        CHECK(has(frag, "* kCreaseStrength * uOutlineStrength * fade;"));
        // The thresholds sit between an eight-sided coin's 45 degrees and a box's 90, as
        // 1 - cos: above 0.29 and under 1.
        CHECK(has(frag, "const float kCreaseMin = 0.45;"));
        CHECK(has(frag, "const float kCreaseMax = 0.85;"));
    }
    SECTION("post.frag asks for two pixels of face on each side: a sliver draws no crease") {
        // Where two boxes meet flush, the side face between them wins a pixel here and there
        // along the seam. Read alone, each such pixel is a 90 degree crease, and every seam
        // of the floor gets a line that flickers. So the neighbour's normal must go on one
        // pixel further, and this pixel's must be the one behind it.
        const std::string frag = textOf("post.frag");
        CHECK(has(frag, "float creaseToward(ivec2 at, ivec2 toward, vec3 center)"));
        CHECK(has(frag, "normalAt(at + 2 * toward)"));
        CHECK(has(frag, "normalAt(at - toward)"));
        // All four directions are asked.
        CHECK(has(frag, "creaseToward(at, ivec2(-1, 0), center)"));
        CHECK(has(frag, "creaseToward(at, ivec2(1, 0), center)"));
        CHECK(has(frag, "creaseToward(at, ivec2(0, -1), center)"));
        CHECK(has(frag, "creaseToward(at, ivec2(0, 1), center)"));
    }
    SECTION("the two shaders that draw onto the window keep their one output") {
        // The interface and the post pass draw to the window, which has one color buffer.
        CHECK_FALSE(has(textOf("post.frag"), "fragNormal"));
        CHECK_FALSE(has(textOf("ui.frag"), "fragNormal"));
    }
}

// ------------------------------------------------------------------ M4.11b: the skyline
TEST_CASE("The sky pass draws the skyline: its mask on a unit of its own, its lights from Sky",
          "[engine][renderer][assets]") {
    installFakeGl();
    Scene s = makeScene();
    const engine::Sky noon{
        .zenith = v3(0.2F, 0.45F, 0.85F),
        .horizon = v3(0.7F, 0.85F, 0.95F),
        .ground = v3(0.45F, 0.48F, 0.5F),
    };
    const auto frame = [&](const engine::Sky& sky) {
        clearRecording();
        s.renderer.setAtmosphere({.sky = sky});
        s.renderer.beginFrame(1600, 900, s.camera);
        s.renderer.submitMesh(s.a, Mat4::identity());
        (void)s.renderer.endFrame();
    };
    const auto uploaded = [](GLint location) {
        std::vector<float> out;
        for (const auto& [where, value] : g.skylineUploads) {
            if (where == location) {
                out.push_back(value);
            }
        }
        return out;
    };

    SECTION("by default the windows are dark: a Sky that says nothing is a day's") {
        STATIC_CHECK(engine::Sky{}.skylineLights == 0.0F);
        frame(noon);
        REQUIRE(uploaded(rendererfake::kLocSkylineLights).size() == 1);
        CHECK(uploaded(rendererfake::kLocSkylineLights)[0] == 0.0F);
    }
    SECTION("the lights are uploaded as Sky has them, once a frame") {
        engine::Sky night = noon;
        night.skylineLights = 1.0F;
        frame(night);
        REQUIRE(uploaded(rendererfake::kLocSkylineLights).size() == 1);
        CHECK(uploaded(rendererfake::kLocSkylineLights)[0] == 1.0F);
        engine::Sky dusk = noon;
        dusk.skylineLights = 0.25F;
        frame(dusk);
        CHECK(uploaded(rendererfake::kLocSkylineLights)[0] == 0.25F);
    }
    SECTION("the sampler names kSkylineTextureUnit, and that unit holds a texture of its own") {
        frame(noon);
        REQUIRE(uploaded(rendererfake::kLocSkyline).size() == 1);
        CHECK(uploaded(rendererfake::kLocSkyline)[0] ==
              static_cast<float>(engine::kSkylineTextureUnit));
        const auto unit = static_cast<GLenum>(GL_TEXTURE0 + engine::kSkylineTextureUnit);
        const auto bind =
            std::ranges::find_if(g.textureBinds, [unit](const auto& b) { return b.first == unit; });
        REQUIRE(bind != g.textureBinds.end());
        CHECK(g.liveTextures.contains(bind->second));
        // No other unit of the frame holds that texture, and nothing else is bound to its unit.
        for (const auto& [where, texture] : g.textureBinds) {
            CHECK((where == unit) == (texture == bind->second));
        }
    }
    SECTION("they are the sky program's uploads, before its draw and before any mesh") {
        frame(noon);
        const auto at = [](const std::string& entry) { return std::ranges::find(g.trace, entry); };
        const auto lights = at("Uniform1f " + std::to_string(rendererfake::kLocSkylineLights));
        const auto sampler = at("Uniform1i " + std::to_string(rendererfake::kLocSkyline));
        REQUIRE_FALSE(g.skyDraws.empty());
        const auto draw = at("DrawArrays " + std::to_string(g.skyDraws.front().vao));
        REQUIRE(lights != g.trace.end());
        REQUIRE(sampler != g.trace.end());
        REQUIRE(draw != g.trace.end());
        CHECK(lights < draw);
        CHECK(sampler < draw);
        // The objects program's own ints and floats did not grow by them.
        for (const auto& [where, value] : g.ints) {
            CHECK(where != rendererfake::kLocSkyline);
        }
        for (const auto& [where, value] : g.floats) {
            CHECK(where != rendererfake::kLocSkylineLights);
        }
    }
}

TEST_CASE("sky.frag declares what SkyPass uploads, and lays the strip out as the tool does",
          "[engine][renderer][assets]") {
    // The fake GL resolves any name it knows; the real driver only the uniforms the shader
    // declares. A renamed uniform would upload to location -1 and change nothing, silently.
    const fs::path root = platform::fs::assetRoot();
    std::ifstream in(root / "shaders" / "sky.frag");
    const std::string frag((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    REQUIRE_FALSE(frag.empty());
    CHECK(frag.find("uniform vec3 uSkyZenith;") != std::string::npos);
    CHECK(frag.find("uniform vec3 uSkyHorizon;") != std::string::npos);
    CHECK(frag.find("uniform vec3 uSkyGround;") != std::string::npos);
    CHECK(frag.find("uniform sampler2D uSkyline;") != std::string::npos);
    // The lights' initialiser is Sky's default: a pass that uploads nothing shows a day.
    CHECK(frag.find("uniform float uSkylineLights = 0.0;") != std::string::npos);
    // tools/skyline.py writes a strip of 90 degrees by 15 (ARC and TOP there); the shader
    // reads it in radians.
    CHECK(frag.find("const float kSkylineArc = 1.5707963;") != std::string::npos);
    CHECK(frag.find("const float kSkylineTop = 0.2617994;") != std::string::npos);
}

TEST_CASE("post.frag declares what Renderer uploads, with PostSettings' defaults",
          "[engine][renderer][assets]") {
    // The fake GL resolves any name it knows; the real driver only the uniforms the shader
    // declares. A renamed uniform would upload to location -1 and change nothing, silently.
    const fs::path root = platform::fs::assetRoot();
    std::ifstream in(root / "shaders" / "post.frag");
    const std::string frag((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    REQUIRE_FALSE(frag.empty());
    CHECK(frag.find("uniform sampler2D uScene;") != std::string::npos);
    // Each setting's initialiser is the struct's default, so a renderer that uploads nothing
    // still shows the scene unchanged.
    STATIC_CHECK(engine::PostSettings{}.vignette == 0.0F);
    STATIC_CHECK(engine::PostSettings{}.saturation == 1.0F);
    STATIC_CHECK(engine::PostSettings{}.contrast == 1.0F);
    STATIC_CHECK(engine::PostSettings{}.tint == v3(1.0F, 1.0F, 1.0F));
    CHECK(frag.find("uniform float uVignette = 0.0;") != std::string::npos);
    CHECK(frag.find("uniform float uSaturation = 1.0;") != std::string::npos);
    CHECK(frag.find("uniform float uContrast = 1.0;") != std::string::npos);
    CHECK(frag.find("uniform vec3 uTint = vec3(1.0);") != std::string::npos);
    // The outline (M4.6c): strength 0 by default, so the pass draws no line until asked. The
    // clip planes' initialisers are Camera's defaults.
    CHECK(frag.find("uniform sampler2D uDepth;") != std::string::npos);
    STATIC_CHECK(engine::PostSettings{}.outline == 0.0F);
    STATIC_CHECK(engine::PostSettings{}.outlineStart == 20.0F);
    STATIC_CHECK(engine::PostSettings{}.outlineEnd == 45.0F);
    STATIC_CHECK(engine::PostSettings{}.outlineStart < engine::PostSettings{}.outlineEnd);
    CHECK(frag.find("uniform float uOutlineStrength = 0.0;") != std::string::npos);
    CHECK(frag.find("uniform float uOutlineStart = 20.0;") != std::string::npos);
    CHECK(frag.find("uniform float uOutlineEnd = 45.0;") != std::string::npos);
    STATIC_CHECK(Camera{}.zNear == 0.1F);
    STATIC_CHECK(Camera{}.zFar == 100.0F);
    CHECK(frag.find("uniform float uNear = 0.1;") != std::string::npos);
    CHECK(frag.find("uniform float uFar = 100.0;") != std::string::npos);
    // Whole texels, so the neighbors are exactly one pixel away and nothing is filtered.
    CHECK(frag.find("texelFetch(uDepth") != std::string::npos);
    // The glass pass leaves alpha below 1 in the scene texture: the window gets alpha 1.
    CHECK(frag.find(", 1.0);") != std::string::npos);

    std::ifstream vin(root / "shaders" / "post.vert");
    const std::string vert((std::istreambuf_iterator<char>(vin)), std::istreambuf_iterator<char>());
    // The triangle's uv is Mesh's third attribute, as in every mesh.
    STATIC_CHECK(Mesh::kUvLocation == 2);
    CHECK(vert.find("layout(location = 2) in vec2 aUv;") != std::string::npos);
    CHECK(vert.find("layout(location = 0) in vec3 aPos;") != std::string::npos);
}

// M4.25: the look of a change of screen is two PostSettings blended.
TEST_CASE("engine::mix blends two PostSettings field by field", "[engine][renderer]") {
    using engine::mix;
    using engine::PostSettings;
    constexpr PostSettings run{.vignette = 0.6F,
                               .saturation = 1.4F,
                               .contrast = 1.2F,
                               .tint = math::Vec3(1.0F, 1.0F, 1.0F),
                               .outline = 0.5F,
                               .outlineStart = 20.0F,
                               .outlineEnd = 40.0F};
    constexpr PostSettings screen{.vignette = 0.8F,
                                  .saturation = 0.6F,
                                  .contrast = 1.0F,
                                  .tint = math::Vec3(0.6F, 0.4F, 0.2F),
                                  .outline = 0.0F,
                                  .outlineStart = 30.0F,
                                  .outlineEnd = 60.0F};
    const auto same = [](const PostSettings& a, const PostSettings& b) {
        return a.vignette == b.vignette && a.saturation == b.saturation &&
               a.contrast == b.contrast && a.tint == b.tint && a.outline == b.outline &&
               a.outlineStart == b.outlineStart && a.outlineEnd == b.outlineEnd;
    };

    SECTION("at 0 it is the first and at 1 the second, exactly: no drift at the ends") {
        CHECK(same(mix(run, screen, 0.0F), run));
        CHECK(same(mix(run, screen, 1.0F), screen));
        CHECK(same(mix(run, run, 0.37F), run));
    }
    SECTION("half way every field is half way") {
        constexpr PostSettings half = mix(run, screen, 0.5F); // usable at compile time
        CHECK(half.vignette == Catch::Approx(0.7F));
        CHECK(half.saturation == Catch::Approx(1.0F));
        CHECK(half.contrast == Catch::Approx(1.1F));
        CHECK(half.tint.x == Catch::Approx(0.8F));
        CHECK(half.tint.y == Catch::Approx(0.7F));
        CHECK(half.tint.z == Catch::Approx(0.6F));
        CHECK(half.outline == Catch::Approx(0.25F));
        CHECK(half.outlineStart == Catch::Approx(25.0F));
        CHECK(half.outlineEnd == Catch::Approx(50.0F));
    }
    SECTION("a quarter of the way it is nearer the first") {
        const PostSettings quarter = mix(run, screen, 0.25F);
        CHECK(quarter.vignette == Catch::Approx(0.65F));
        CHECK(quarter.outlineEnd == Catch::Approx(45.0F));
    }
}

TEST_CASE("Post settings: they reach the post shader every frame, neutral by default",
          "[engine][renderer][assets]") {
    installFakeGl();
    Scene s = makeScene();
    const auto frame = [&] {
        clearRecording();
        s.renderer.beginFrame(1600, 900, s.camera);
        s.renderer.submitMesh(s.a, Mat4::identity());
        (void)s.renderer.endFrame();
    };
    // The one upload of `location` this frame.
    const auto uploaded = [](GLint location) {
        std::array<float, 3> value{-1.0F, -1.0F, -1.0F};
        int count = 0;
        for (const PostUpload& u : g.postUploads) {
            if (u.location == location) {
                value = u.value;
                ++count;
            }
        }
        CHECK(count == 1);
        return value;
    };

    SECTION("the defaults change nothing: the scene reaches the window as it was drawn") {
        STATIC_CHECK(engine::PostSettings{}.vignette == 0.0F);
        STATIC_CHECK(engine::PostSettings{}.saturation == 1.0F);
        STATIC_CHECK(engine::PostSettings{}.contrast == 1.0F);
        frame();
        CHECK(uploaded(kLocVignette)[0] == 0.0F);
        CHECK(uploaded(kLocSaturation)[0] == 1.0F);
        CHECK(uploaded(kLocContrast)[0] == 1.0F);
        CHECK(uploaded(kLocTint) == std::array<float, 3>{1.0F, 1.0F, 1.0F});
    }
    SECTION("the outline is off by default, with its fade range and the camera's clip planes") {
        frame();
        CHECK(uploaded(kLocOutlineStrength)[0] == 0.0F);
        CHECK(uploaded(kLocOutlineStart)[0] == 20.0F);
        CHECK(uploaded(kLocOutlineEnd)[0] == 45.0F);
        CHECK(uploaded(kLocNear)[0] == s.camera.zNear);
        CHECK(uploaded(kLocFar)[0] == s.camera.zFar);
    }
    SECTION("the outline's settings go up as given") {
        s.renderer.setAtmosphere(
            {.post = {.outline = 0.7F, .outlineStart = 12.0F, .outlineEnd = 30.0F}});
        frame();
        CHECK(uploaded(kLocOutlineStrength)[0] == 0.7F);
        CHECK(uploaded(kLocOutlineStart)[0] == 12.0F);
        CHECK(uploaded(kLocOutlineEnd)[0] == 30.0F);
        CHECK(uploaded(kLocVignette)[0] == 0.0F); // and the grade stays neutral
    }
    SECTION("the clip planes are the camera's of this frame: depth becomes metres with them") {
        // The depth buffer was written with this frame's projection. Planes from another
        // camera would turn the same depth into another distance and move every line.
        s.camera.zNear = 0.5F;
        s.camera.zFar = 80.0F;
        frame();
        CHECK(uploaded(kLocNear)[0] == 0.5F);
        CHECK(uploaded(kLocFar)[0] == 80.0F);
        s.camera.zFar = 250.0F;
        frame();
        CHECK(uploaded(kLocNear)[0] == 0.5F);
        CHECK(uploaded(kLocFar)[0] == 250.0F);
    }
    SECTION("what the atmosphere was given is what goes up") {
        s.renderer.setAtmosphere({.post = {.vignette = 0.35F,
                                           .saturation = 1.15F,
                                           .contrast = 1.1F,
                                           .tint = v3(1.0F, 0.95F, 0.9F)}});
        frame();
        CHECK(uploaded(kLocVignette)[0] == 0.35F);
        CHECK(uploaded(kLocSaturation)[0] == 1.15F);
        CHECK(uploaded(kLocContrast)[0] == 1.1F);
        CHECK(uploaded(kLocTint) == std::array<float, 3>{1.0F, 0.95F, 0.9F});
    }
    SECTION("they are uploaded to the post program, before its draw") {
        s.renderer.setAtmosphere({.post = {.vignette = 0.5F}});
        frame();
        REQUIRE(g.postDraws.size() == 1);
        REQUIRE(g.postUploads.size() == 9); // four of the grade, five of the outline
        for (const PostUpload& u : g.postUploads) {
            // glUniform goes to the current program: with another one current, a setting
            // would land on a mesh uniform that happens to share the location.
            CHECK(u.program == g.postDraws.front().program);
        }
        const auto vignette =
            std::ranges::find(g.trace, "Uniform1f " + std::to_string(kLocVignette));
        const auto triangle = "DrawArrays " + std::to_string(g.postDraws.front().vao);
        const auto sky = std::ranges::find(g.trace, triangle);
        REQUIRE(sky != g.trace.end());
        const auto post = std::find(sky + 1, g.trace.end(), triangle);
        REQUIRE(vignette != g.trace.end());
        REQUIRE(post != g.trace.end());
        CHECK(vignette < post);
    }
    SECTION("the settings are read every frame, and stay until changed") {
        s.renderer.setAtmosphere({.post = {.vignette = 0.8F}});
        frame();
        CHECK(uploaded(kLocVignette)[0] == 0.8F);
        frame();
        CHECK(uploaded(kLocVignette)[0] == 0.8F);
        s.renderer.setAtmosphere({.post = engine::PostSettings{}});
        frame();
        CHECK(uploaded(kLocVignette)[0] == 0.0F);
    }
    SECTION("the meshes' own uniforms are untouched by them") {
        s.renderer.setAtmosphere(
            {.post = {.vignette = 1.0F, .saturation = 0.0F, .contrast = 2.0F}});
        frame();
        // The objects program's floats are still only the fog's: twice each, scene and overlays.
        CHECK(g.floats.size() == 4);
        for (const auto& [location, value] : g.floats) {
            CHECK((location == kLocFogStart || location == kLocFogEnd));
        }
        CHECK(g.vec3s.size() == 3); // light direction, eye, fog color
    }
}

// ------------------------------------------------------------------ the atmosphere
TEST_CASE("The atmosphere is one value: its defaults change nothing, a set replaces all of it",
          "[engine][renderer][assets]") {
    STATIC_CHECK(engine::Atmosphere{}.fogStart == engine::kNoFog);
    STATIC_CHECK(engine::Atmosphere{}.fogEnd == engine::kNoFog);
    STATIC_CHECK(engine::Atmosphere{}.lightDirection == engine::kDefaultLightDirection);
    STATIC_CHECK(engine::Atmosphere{}.post.vignette == 0.0F);
    STATIC_CHECK(engine::Atmosphere{}.post.saturation == 1.0F);

    installFakeGl();
    Scene s = makeScene();
    // One frame with a mesh; then the last fog start, vignette and light direction uploaded.
    struct Seen {
        float fogStart{-1.0F};
        float vignette{-1.0F};
        std::array<float, 3> light{};
    };
    const auto frame = [&] {
        clearRecording();
        g.floats.clear();
        g.vec3s.clear();
        s.renderer.beginFrame(1600, 900, s.camera);
        s.renderer.submitMesh(s.a, Mat4::identity());
        (void)s.renderer.endFrame();
        Seen seen;
        for (const auto& [location, value] : g.floats) {
            if (location == kLocFogStart && seen.fogStart < 0.0F) {
                seen.fogStart = value; // the first is the solids', the second the overlays'
            }
        }
        for (const PostUpload& u : g.postUploads) {
            if (u.location == kLocVignette) {
                seen.vignette = u.value[0];
            }
        }
        for (const auto& [location, value] : g.vec3s) {
            if (location == rendererfake::kLocLightDirection) {
                seen.light = value;
            }
        }
        return seen;
    };

    const Vec3 up = v3(0.0F, 1.0F, 0.0F);
    s.renderer.setAtmosphere({
        .fogStart = 12.0F,
        .fogEnd = 34.0F,
        .lightDirection = up,
        .post = {.vignette = 0.5F},
    });
    const Seen set = frame();
    CHECK(set.fogStart == 12.0F);
    CHECK(set.vignette == 0.5F);
    CHECK(set.light == std::array<float, 3>{0.0F, 1.0F, 0.0F});

    SECTION("it stays as set from frame to frame") {
        const Seen again = frame();
        CHECK(again.fogStart == 12.0F);
        CHECK(again.vignette == 0.5F);
    }
    SECTION("a set that names only the sky puts every other field back to its default") {
        s.renderer.setAtmosphere({.sky = {.zenith = v3(0.0F, 0.0F, 0.1F),
                                          .horizon = v3(0.1F, 0.2F, 0.3F),
                                          .ground = v3(0.0F, 0.0F, 0.0F)}});
        const Seen reset = frame();
        CHECK(reset.fogStart == engine::kNoFog);
        CHECK(reset.vignette == 0.0F);
        const Vec3 sun = engine::kDefaultLightDirection;
        CHECK(reset.light == std::array<float, 3>{sun.x, sun.y, sun.z});
    }
}

// ------------------------------------------------------------------ the passes alone
TEST_CASE("Each pass owns its shader and its textures, and the renderer names their limits",
          "[engine][renderer][assets]") {
    STATIC_CHECK(Renderer::kCanvasHeight == engine::UiPass::kCanvasHeight);
    STATIC_CHECK(Renderer::kUiAtlasSpread == engine::UiPass::kUiAtlasSpread);
    STATIC_CHECK(Renderer::kMaxBrightnessZones == engine::ObjectPass::kMaxBrightnessZones);
    STATIC_CHECK(Renderer::kMaxPointLights == engine::ObjectPass::kMaxPointLights);
    STATIC_CHECK(Renderer::kBrightnessBlend == engine::ObjectPass::kBrightnessBlend);
    // Eight samplers in a frame, eight units: no pass reads what another left bound.
    const std::set<int> units{engine::kPaletteTextureUnit,    engine::kEmissiveLightMaskTextureUnit,
                              engine::kSceneColorTextureUnit, engine::kSceneDepthTextureUnit,
                              engine::kUiFontMapTextureUnit,  engine::kUiPictureMapTextureUnit,
                              engine::kSkylineTextureUnit,    engine::kSceneNormalTextureUnit};
    CHECK(units.size() == 8);

    installFakeGl();
    const fs::path root = platform::fs::assetRoot();

    SECTION("the sky pass: one program and the skyline mask") {
        {
            const std::optional<engine::SkyPass> pass = engine::SkyPass::create(root);
            REQUIRE(pass.has_value());
            CHECK(g.livePrograms.size() == 1);
            CHECK(g.liveTextures.size() == 1);
        }
        CHECK(g.livePrograms.empty());
        CHECK(g.liveTextures.empty());
    }
    SECTION("the object pass: one program, the palette and the mask") {
        {
            const std::optional<engine::ObjectPass> pass = engine::ObjectPass::create(root);
            REQUIRE(pass.has_value());
            CHECK(g.livePrograms.size() == 1);
            CHECK(g.liveTextures.size() == 2);
        }
        CHECK(g.livePrograms.empty());
        CHECK(g.liveTextures.empty());
    }
    SECTION("the post pass: one program; the target it reads is the renderer's") {
        {
            const std::optional<engine::PostPass> pass = engine::PostPass::create(root);
            REQUIRE(pass.has_value());
            CHECK(g.livePrograms.size() == 1);
            CHECK(g.liveTextures.empty());
            CHECK(g.liveFramebuffers.empty());
        }
        CHECK(g.livePrograms.empty());
    }
    SECTION("the ui pass: one program, the font atlas and the picture atlas") {
        {
            const std::optional<engine::UiPass> pass = engine::UiPass::create(root);
            REQUIRE(pass.has_value());
            CHECK(g.livePrograms.size() == 1);
            CHECK(g.liveTextures.size() == 2);
        }
        CHECK(g.livePrograms.empty());
        CHECK(g.liveTextures.empty());
    }
    SECTION("a root without the assets gives no pass, prints why and leaves nothing behind") {
        const fs::path missing = root / "does_not_exist";
        const CaptureStderr err;
        CHECK_FALSE(engine::SkyPass::create(missing).has_value());
        CHECK_FALSE(engine::ObjectPass::create(missing).has_value());
        CHECK_FALSE(engine::PostPass::create(missing).has_value());
        CHECK_FALSE(engine::UiPass::create(missing).has_value());
        CHECK(err.str().find("sky.vert") != std::string::npos);
        CHECK(err.str().find("objects.vert") != std::string::npos);
        CHECK(err.str().find("post.vert") != std::string::npos);
        CHECK(err.str().find("ui.vert") != std::string::npos);
        CHECK(g.livePrograms.empty());
        CHECK(g.liveTextures.empty());
    }
}
