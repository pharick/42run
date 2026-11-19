// M4.17a: engine::Renderer, the interface: the canvas the quads are placed on, and submitUi's
// pass, the frame's last, read back uniform by uniform (the rectangle, the fills, the border, the
// glyph mode of M4.17b, the atlas and the size of a pixel). Every frame goes through
// support/renderer_fake.hpp with the real assets/ copy. The frame and its lists are in
// test_renderer.cpp, the sky, glass and post passes in test_renderer_passes.cpp.

#include "engine/gpu/mesh.hpp"
#include "engine/math/mat4.hpp"
#include "engine/math/transform.hpp"
#include "engine/math/vec.hpp"
#include "engine/render/renderer.hpp"
#include "support/renderer_fake.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

using engine::FrameStats;
using engine::Renderer;
using engine::UiQuad;
using math::Mat4;
using rendererfake::approxEq;
using rendererfake::clearRecording;
using rendererfake::DrawCall;
using rendererfake::g;
using rendererfake::installFakeGl;
using rendererfake::kLocUiBorder;
using rendererfake::kLocUiBorderWidth;
using rendererfake::kLocUiCell;
using rendererfake::kLocUiCut;
using rendererfake::kLocUiFillLeft;
using rendererfake::kLocUiFillRight;
using rendererfake::kLocUiFontMap;
using rendererfake::kLocUiPictureMap;
using rendererfake::kLocUiPixel;
using rendererfake::kLocUiProjection;
using rendererfake::kLocUiRadius;
using rendererfake::kLocUiRect;
using rendererfake::kLocUiSource;
using rendererfake::kLocUiSpread;
using rendererfake::kLocUiWeight;
using rendererfake::kLocViewProjection;
using rendererfake::makeScene;
using rendererfake::Scene;
using rendererfake::UiUpload;
using rendererfake::uploadsAt;

// ------------------------------------------------------------------ the interface canvas
// M2.8 drew glyph meshes on this canvas in a pass of their own; M4.17d let that pass go, and the
// interface quads are what is left on it.
TEST_CASE("The interface canvas is kCanvasHeight units high and as wide as the window's aspect",
          "[engine][renderer][assets]") {
    installFakeGl();
    Scene s = makeScene();
    STATIC_CHECK(Renderer::kCanvasHeight == 100.0F);

    s.renderer.beginFrame(1600, 900, s.camera);
    CHECK_THAT(s.renderer.canvasWidth(), Catch::Matchers::WithinAbs(100.0 * 16.0 / 9.0, 1e-3));
    (void)s.renderer.endFrame();
    s.renderer.beginFrame(800, 600, s.camera);
    CHECK_THAT(s.renderer.canvasWidth(), Catch::Matchers::WithinAbs(100.0 * 4.0 / 3.0, 1e-3));
    (void)s.renderer.endFrame();

    SECTION("a zero-height framebuffer gives a square canvas, not a NaN") {
        s.renderer.beginFrame(0, 0, s.camera);
        CHECK_THAT(s.renderer.canvasWidth(), Catch::Matchers::WithinAbs(100.0, 1e-3));
    }
}

// ------------------------------------------------------------------ M4.17a: interface quads
namespace {

// The uploads of one interface uniform, in call order.
std::vector<UiUpload> uiUploadsAt(GLint location) {
    std::vector<UiUpload> out;
    for (const UiUpload& upload : g.uiUploads) {
        if (upload.location == location) {
            out.push_back(upload);
        }
    }
    return out;
}

std::array<float, 4> asArray(math::Vec4 v) {
    return {v.x, v.y, v.z, v.w};
}

// The mockups' panel: solid on the left, fading out to the right, no outline.
UiQuad panelQuad() {
    return {
        .origin = math::Vec2(0.0F, 0.0F),
        .size = math::Vec2(58.0F, 100.0F),
        .fill = math::Vec4(0.065F, 0.105F, 0.13F, 0.97F),
        .fillRight = math::Vec4(0.065F, 0.105F, 0.13F, 0.0F),
        .border = math::Vec4(0.0F, 0.0F, 0.0F, 0.0F),
        .borderWidth = 0.0F,
        .radius = 0.0F,
        .cut = math::Vec4(0.0F, 0.0F, 0.0F, 0.0F),
        .cell = math::Vec4(0.0F, 0.0F, 0.0F, 0.0F), // no source and no weight: the defaults
    };
}

// An outlined button with one cut corner, read from the font atlas: every field differs from
// the panel's. No real quad is both; this one is here to tell the uniforms apart.
UiQuad buttonQuad() {
    return {
        .origin = math::Vec2(10.5F, 25.9F),
        .size = math::Vec2(44.4F, 7.3F),
        .fill = math::Vec4(0.31F, 0.88F, 0.84F, 1.0F),
        .fillRight = math::Vec4(0.11F, 0.17F, 0.2F, 1.0F),
        .border = math::Vec4(0.34F, 0.44F, 0.47F, 1.0F),
        .borderWidth = 0.15F,
        .radius = 0.4F,
        .cut = math::Vec4(0.25F, 0.5F, 1.3F, 0.75F),
        .source = engine::UiSource::Glyph,
        .cell = math::Vec4(0.8125F, 0.75F, 0.0625F, 0.125F),
        .weight = 1.25F,
    };
}

} // namespace

TEST_CASE("submitUi draws the interface's rectangles last, after the wireframes",
          "[engine][renderer][assets]") {
    installFakeGl();
    Scene s = makeScene();
    const UiQuad panel = panelQuad();
    const UiQuad button = buttonQuad();

    // Submitted between the other lists on purpose: the pass order is the renderer's.
    s.renderer.beginFrame(1600, 900, s.camera);
    s.renderer.submitUi(panel);
    s.renderer.submitMesh(s.a, Mat4::identity());
    s.renderer.submitWireframe(s.b, Mat4::identity());
    s.renderer.submitUi(button);
    const FrameStats stats = s.renderer.endFrame();

    // The lit mesh, the wireframe, the two quads.
    REQUIRE(g.draws.size() == 4);
    const DrawCall& lit = g.draws[0];
    const DrawCall& wire = g.draws[1];
    const DrawCall& first = g.draws[2];
    const DrawCall& second = g.draws[3];
    REQUIRE(g.skyDraws.size() == 1);
    REQUIRE(g.postDraws.size() == 1);

    SECTION("stats: each submit is counted, and each quad is one more draw call") {
        CHECK(stats.uiQuads == 2);
        CHECK(stats.drawCalls == 4);
        CHECK(stats.submitted == 1);
        CHECK(stats.wireframes == 1);
        CHECK(stats.blendedDraws == 0); // that counter is the glass pass's
        CHECK(s.renderer.lastFrameStats().uiQuads == 2);
    }
    SECTION("every quad is the renderer's own unit quad: six indices from offset 0") {
        for (const DrawCall& quad : {first, second}) {
            CHECK(quad.mode == GL_TRIANGLES);
            CHECK(quad.type == GL_UNSIGNED_INT);
            CHECK(quad.count == 6);
            CHECK(quad.offset == 0);
            CHECK(quad.vao != 0);
            CHECK(quad.vao != s.a.vao());
            CHECK(quad.vao != s.b.vao());
            CHECK(quad.vao != g.skyDraws.front().vao); // not the full-screen triangle either
        }
        CHECK(first.vao == second.vao); // one mesh for all of them
        // Bound once for the whole pass, then unbound: the rectangle travels in uRect.
        CHECK(std::ranges::count(g.vaoBinds, first.vao) == 1);
    }
    SECTION("onto the window, with a program of its own") {
        for (const DrawCall& quad : {first, second}) {
            CHECK(quad.framebuffer == 0); // past the post pass: no vignette, no outline on it
            CHECK(g.livePrograms.contains(quad.program));
            CHECK(quad.program == g.uiProgram);
            CHECK(quad.program != lit.program);
            CHECK(quad.program != g.skyDraws.front().program);
            CHECK(quad.program != g.postDraws.front().program);
        }
    }
    SECTION("blended with straight alpha, no depth test, back faces still culled") {
        for (const DrawCall& quad : {first, second}) {
            CHECK(quad.blend);
            CHECK_FALSE(quad.depthTest); // painter's order: a later quad covers an earlier one
            CHECK(quad.cullFace);
        }
        CHECK(g.blendSource == GL_SRC_ALPHA);
        CHECK(g.blendDestination == GL_ONE_MINUS_SRC_ALPHA);
    }
    SECTION("the order: the post pass, the wireframes, the quads") {
        const auto at = [](const std::string& entry) { return std::ranges::find(g.trace, entry); };
        // By reference: MSVC's checked iterators are not cheap to copy, and clang-tidy says so.
        const auto after = [](const auto& from, const std::string& entry) {
            return std::find(from + 1, g.trace.end(), entry);
        };
        // The renderer's triangle is drawn twice: the sky, then the post pass.
        const std::string triangleDraw = "DrawArrays " + std::to_string(g.postDraws.front().vao);
        const auto postDraw = after(at(triangleDraw), triangleDraw);
        const auto fill = at("PolygonMode FILL"); // the wireframes are over
        const auto quadDraw = at("DrawElements " + std::to_string(first.vao));
        const auto wireDraw = at("DrawElements " + std::to_string(s.b.vao()));
        for (const auto& it : {postDraw, fill, quadDraw, wireDraw}) {
            REQUIRE(it != g.trace.end());
        }
        CHECK(postDraw < wireDraw);
        CHECK(wireDraw < fill);
        CHECK(fill < quadDraw); // drawn filled, not as lines
        CHECK(wire.vao == s.b.vao());
        // Nothing is drawn over the interface: its quads are the frame's last draws.
        CHECK(after(quadDraw, "DrawElements " + std::to_string(s.b.vao())) == g.trace.end());
        CHECK(after(quadDraw, "DrawElements " + std::to_string(s.a.vao())) == g.trace.end());
    }
    SECTION("the pass leaves nothing behind, and the next frame's solids are depth-tested") {
        CHECK(g.boundVao == 0);
        CHECK_FALSE(g.enabled.contains(GL_BLEND));
        CHECK(g.enabled.contains(GL_CULL_FACE));
        CHECK(g.depthMask);
        CHECK(g.currentProgram == g.uiProgram); // the interface pass is the frame's last
        // The depth test goes off for the post pass and stays off to the end of the frame: the
        // HUD pass that used to turn it back on is gone (M4.17d). beginFrame does it now.
        CHECK_FALSE(g.enabled.contains(GL_DEPTH_TEST));
        s.renderer.beginFrame(1600, 900, s.camera);
        CHECK(g.enabled.contains(GL_DEPTH_TEST));
        s.renderer.submitMesh(s.a, Mat4::identity());
        (void)s.renderer.endFrame();
        REQUIRE(g.draws.size() == 5);
        CHECK(g.draws[4].vao == s.a.vao()); // not the quad's VAO, which the pass unbound
        CHECK(g.draws[4].depthTest);
        CHECK_FALSE(g.draws[4].blend);
    }
    SECTION("the wireframe before it is not blended and not drawn with the interface program") {
        CHECK_FALSE(wire.blend);
        CHECK(wire.program == lit.program);
    }
    SECTION("each quad's ten uniforms go up in submit order, before its draw") {
        // `draws` is how many DrawElements came before the upload: 2 for the first quad (the
        // lit mesh and the wireframe), 3 for the second.
        const auto check = [](GLint location, std::array<float, 4> one, std::array<float, 4> two) {
            const std::vector<UiUpload> uploads = uiUploadsAt(location);
            INFO("uniform location " << location);
            REQUIRE(uploads.size() == 2);
            CHECK(uploads[0].value == one);
            CHECK(uploads[1].value == two);
            CHECK(uploads[0].draws == 2);
            CHECK(uploads[1].draws == 3);
            CHECK(uploads[0].program == g.uiProgram);
            CHECK(uploads[1].program == g.uiProgram);
        };
        // uRect packs the corner and the size: xy the origin, zw the width and the height.
        check(kLocUiRect, {0.0F, 0.0F, 58.0F, 100.0F}, {10.5F, 25.9F, 44.4F, 7.3F});
        check(kLocUiFillLeft, asArray(panel.fill), asArray(button.fill));
        check(kLocUiFillRight, asArray(panel.fillRight), asArray(button.fillRight));
        check(kLocUiBorder, asArray(panel.border), asArray(button.border));
        // Top left, top right, bottom right, bottom left, as UiQuad::cut lists them.
        check(kLocUiCut, asArray(panel.cut), {0.25F, 0.5F, 1.3F, 0.75F});
        check(kLocUiBorderWidth, {0.0F, 0.0F, 0.0F, 0.0F}, {0.15F, 0.0F, 0.0F, 0.0F});
        check(kLocUiRadius, {0.0F, 0.0F, 0.0F, 0.0F}, {0.4F, 0.0F, 0.0F, 0.0F});
        // M4.17b. The source as ui.frag's int: 0 the rectangle's own edge, 1 the font atlas'. A
        // quad that names no source is a shape, with no cell and no weight.
        check(kLocUiSource, {0.0F, 0.0F, 0.0F, 0.0F}, {1.0F, 0.0F, 0.0F, 0.0F});
        check(kLocUiCell, {0.0F, 0.0F, 0.0F, 0.0F}, {0.8125F, 0.75F, 0.0625F, 0.125F});
        check(kLocUiWeight, {0.0F, 0.0F, 0.0F, 0.0F}, {1.25F, 0.0F, 0.0F, 0.0F});
        CHECK(panel.source == engine::UiSource::Shape);
        CHECK(static_cast<int>(engine::UiSource::Shape) == 0);
        CHECK(static_cast<int>(engine::UiSource::Glyph) == 1);
    }
    SECTION("the font atlas is bound on a unit of its own and named to the shader once") {
        // M4.17b. Units 0 to 3 hold the palette, the mask, the scene and its depth.
        const std::vector<UiUpload> samplers = uiUploadsAt(kLocUiFontMap);
        REQUIRE(samplers.size() == 1);
        CHECK(samplers[0].value[0] == 4.0F);
        CHECK(samplers[0].program == g.uiProgram);
        CHECK(samplers[0].draws <= 2); // before the first quad
        const auto heldOn = [](GLenum unit) {
            const auto bind =
                std::ranges::find_if(g.textureBinds.rbegin(), g.textureBinds.rend(),
                                     [unit](const auto& b) { return b.first == unit; });
            REQUIRE(bind != g.textureBinds.rend());
            return bind->second;
        };
        const GLuint atlas = heldOn(GL_TEXTURE4);
        CHECK(g.liveTextures.contains(atlas));
        for (const GLenum unit :
             {GLenum{GL_TEXTURE0}, GLenum{GL_TEXTURE1}, GLenum{GL_TEXTURE2}, GLenum{GL_TEXTURE3}}) {
            CHECK(heldOn(unit) != atlas);
        }
        // Bound once a frame, not once a quad.
        CHECK(std::ranges::count(g.textureBinds, std::pair<GLenum, GLuint>{GL_TEXTURE4, atlas}) ==
              1);

        // A distance field is read between its texels: that is what makes one atlas sharp at
        // every size. The palette and the mask are grids of flat swatches and must not blend.
        CHECK(g.minFilters.at(atlas) == GL_LINEAR);
        CHECK(g.magFilters.at(atlas) == GL_LINEAR);
        for (const GLenum unit : {GLenum{GL_TEXTURE0}, GLenum{GL_TEXTURE1}}) {
            CHECK(g.minFilters.at(heldOn(unit)) == GL_NEAREST);
            CHECK(g.magFilters.at(heldOn(unit)) == GL_NEAREST);
        }
    }
    SECTION("the atlas' spread goes up once a frame: what turns a texel's value into texels") {
        const std::vector<UiUpload> spreads = uiUploadsAt(kLocUiSpread);
        REQUIRE(spreads.size() == 1);
        CHECK(spreads[0].value[0] == Renderer::kUiAtlasSpread);
        CHECK(spreads[0].program == g.uiProgram);
        CHECK(spreads[0].draws <= 2);
    }
    SECTION("the canvas projection and the size of a pixel go up once a frame, before the quads") {
        const std::vector<Mat4> projections = uploadsAt(kLocUiProjection);
        REQUIRE(projections.size() == 1);
        // The canvas: kCanvasHeight units high, as wide as the aspect makes it, origin bottom-left.
        CHECK(approxEq(math::orthographic(0.0F, s.renderer.canvasWidth(), 0.0F,
                                          Renderer::kCanvasHeight, -1.0F, 1.0F),
                       projections[0].m));
        const auto projectionAt =
            std::ranges::find(g.trace, "UniformMatrix4fv " + std::to_string(kLocUiProjection));
        const auto quadDraw =
            std::ranges::find(g.trace, "DrawElements " + std::to_string(first.vao));
        CHECK(projectionAt < quadDraw);
        // The objects program's matrix is the world camera's alone.
        CHECK(uploadsAt(kLocViewProjection).size() == 1);

        // uPixel: canvas units per framebuffer pixel, what the shader's edge ramp is one of.
        const std::vector<UiUpload> pixels = uiUploadsAt(kLocUiPixel);
        REQUIRE(pixels.size() == 1);
        CHECK_THAT(pixels[0].value[0], Catch::Matchers::WithinRel(100.0F / 900.0F, 1e-6F));
        CHECK(pixels[0].draws <= 2);
        CHECK(pixels[0].program == g.uiProgram);
    }
    SECTION("the list is per frame") {
        clearRecording();
        s.renderer.beginFrame(1600, 900, s.camera);
        const FrameStats next = s.renderer.endFrame();
        CHECK(next.uiQuads == 0);
        CHECK(next.drawCalls == 0);
        CHECK(g.draws.empty());
        CHECK(uiUploadsAt(kLocUiRect).empty());
    }
}

TEST_CASE("submitUi keeps the quad it is given and the order it is given in",
          "[engine][renderer][assets]") {
    installFakeGl();
    Scene s = makeScene();

    SECTION("the quad is copied at the call: a later change does not reach the frame") {
        UiQuad quad = buttonQuad();
        s.renderer.beginFrame(1280, 720, s.camera);
        s.renderer.submitUi(quad);
        quad.origin = math::Vec2(90.0F, 90.0F);
        quad.fill = math::Vec4(1.0F, 0.0F, 0.0F, 1.0F);
        quad.radius = 3.0F;
        (void)s.renderer.endFrame();

        const UiQuad original = buttonQuad();
        REQUIRE(uiUploadsAt(kLocUiRect).size() == 1);
        CHECK(uiUploadsAt(kLocUiRect)[0].value == std::array<float, 4>{10.5F, 25.9F, 44.4F, 7.3F});
        CHECK(uiUploadsAt(kLocUiFillLeft)[0].value == asArray(original.fill));
        CHECK(uiUploadsAt(kLocUiRadius)[0].value[0] == original.radius);
    }
    SECTION("painter's order: quads are drawn as submitted, never sorted") {
        // Five quads told apart by their x, submitted right to left and out of size order.
        const std::array<float, 5> xs{80.0F, 10.0F, 120.0F, 40.0F, 0.0F};
        s.renderer.beginFrame(1280, 720, s.camera);
        for (const float x : xs) {
            UiQuad quad = panelQuad();
            quad.origin = math::Vec2(x, 50.0F);
            quad.size = math::Vec2(200.0F - x, 5.0F);
            s.renderer.submitUi(quad);
        }
        const FrameStats stats = s.renderer.endFrame();

        CHECK(stats.uiQuads == 5);
        const std::vector<UiUpload> rects = uiUploadsAt(kLocUiRect);
        REQUIRE(rects.size() == xs.size());
        for (std::size_t i = 0; i < xs.size(); ++i) {
            INFO("quad " << i);
            CHECK(rects[i].value[0] == xs[i]);
            CHECK(rects[i].draws == i); // its own draw is the next one
        }
    }
    SECTION("a frame with no quads draws none and counts none") {
        s.renderer.beginFrame(1280, 720, s.camera);
        s.renderer.submitMesh(s.a, Mat4::identity());
        const FrameStats stats = s.renderer.endFrame();
        CHECK(stats.uiQuads == 0);
        CHECK(stats.drawCalls == 1);
        REQUIRE(g.draws.size() == 1);
        CHECK(g.draws[0].vao == s.a.vao());
        CHECK_FALSE(g.draws[0].blend);
        CHECK(uiUploadsAt(kLocUiRect).empty());
    }
    SECTION("uPixel follows the framebuffer's height alone") {
        // 100 canvas units is the height whatever the window: a pixel is 100 / height of them.
        // The width changes the canvas' width, not the size of a pixel.
        const auto pixelAt = [&s](int width, int height) {
            clearRecording();
            s.renderer.beginFrame(width, height, s.camera);
            s.renderer.submitUi(panelQuad());
            (void)s.renderer.endFrame();
            const std::vector<UiUpload> pixels = uiUploadsAt(kLocUiPixel);
            REQUIRE(pixels.size() == 1);
            return pixels[0].value[0];
        };
        CHECK_THAT(pixelAt(1280, 720), Catch::Matchers::WithinRel(100.0F / 720.0F, 1e-6F));
        CHECK_THAT(pixelAt(3840, 2160), Catch::Matchers::WithinRel(100.0F / 2160.0F, 1e-6F));
        CHECK_THAT(pixelAt(960, 720), Catch::Matchers::WithinRel(100.0F / 720.0F, 1e-6F));
        CHECK_THAT(pixelAt(2560, 720), Catch::Matchers::WithinRel(100.0F / 720.0F, 1e-6F));
    }
    SECTION("a minimised window draws no quad and divides by no height") {
        // 0 x 0: there is no target, so the frame is skipped whole, uPixel's division included.
        s.renderer.beginFrame(0, 0, s.camera);
        s.renderer.submitUi(panelQuad());
        (void)s.renderer.endFrame();
        CHECK(g.draws.empty());
        CHECK(g.uiUploads.empty());
        CHECK(uploadsAt(kLocUiProjection).empty());
    }
    SECTION("the quads of a frame do not leak into the next") {
        s.renderer.beginFrame(1280, 720, s.camera);
        s.renderer.submitUi(panelQuad());
        s.renderer.submitUi(buttonQuad());
        (void)s.renderer.endFrame();
        clearRecording();
        s.renderer.beginFrame(1280, 720, s.camera);
        s.renderer.submitUi(buttonQuad());
        const FrameStats stats = s.renderer.endFrame();
        CHECK(stats.uiQuads == 1);
        CHECK(g.draws.size() == 1);
        CHECK(uiUploadsAt(kLocUiRect).size() == 1);
    }
}

// ------------------------------------------------------------------ pictures (M4.18a)
// M4.25: how a screen slides. The offset is added on the way in, to every quad after it.
TEST_CASE("setUiOffset moves the quads submitted after it, until the next call or frame",
          "[engine][renderer][assets]") {
    installFakeGl();
    Scene s = makeScene();
    const UiQuad quad = buttonQuad(); // at (10.5, 25.9), 44.4 by 7.3
    const auto rects = [] {
        std::vector<std::array<float, 4>> out;
        for (const auto& upload : uiUploadsAt(kLocUiRect)) {
            out.push_back(upload.value);
        }
        return out;
    };

    SECTION("a quad before the call stays, the ones after it move, and the size is kept") {
        s.renderer.beginFrame(1280, 720, s.camera);
        s.renderer.submitUi(quad);
        s.renderer.setUiOffset(math::Vec2(-20.0F, 3.0F));
        s.renderer.submitUi(quad);
        s.renderer.submitUi(quad);
        (void)s.renderer.endFrame();
        const auto drawn = rects();
        REQUIRE(drawn.size() == 3);
        CHECK(drawn[0] == std::array<float, 4>{10.5F, 25.9F, 44.4F, 7.3F});
        CHECK(drawn[1][0] == Catch::Approx(-9.5F));
        CHECK(drawn[1][1] == Catch::Approx(28.9F));
        CHECK(drawn[1][2] == 44.4F);
        CHECK(drawn[1][3] == 7.3F);
        CHECK(drawn[2] == drawn[1]);
    }
    SECTION("the next call replaces it, and (0, 0) puts the quads back") {
        s.renderer.beginFrame(1280, 720, s.camera);
        s.renderer.setUiOffset(math::Vec2(50.0F, 0.0F));
        s.renderer.submitUi(quad);
        s.renderer.setUiOffset(math::Vec2(0.0F, -5.0F)); // not added to the first
        s.renderer.submitUi(quad);
        s.renderer.setUiOffset(math::Vec2(0.0F, 0.0F));
        s.renderer.submitUi(quad);
        (void)s.renderer.endFrame();
        const auto drawn = rects();
        REQUIRE(drawn.size() == 3);
        CHECK(drawn[0][0] == Catch::Approx(60.5F));
        CHECK(drawn[0][1] == 25.9F);
        CHECK(drawn[1][0] == 10.5F);
        CHECK(drawn[1][1] == Catch::Approx(20.9F));
        CHECK(drawn[2] == std::array<float, 4>{10.5F, 25.9F, 44.4F, 7.3F});
    }
    SECTION("beginFrame puts it back: an offset left set does not reach the next frame") {
        s.renderer.beginFrame(1280, 720, s.camera);
        s.renderer.setUiOffset(math::Vec2(-30.0F, 0.0F));
        s.renderer.submitUi(quad);
        (void)s.renderer.endFrame();
        clearRecording();
        s.renderer.beginFrame(1280, 720, s.camera);
        s.renderer.submitUi(quad);
        (void)s.renderer.endFrame();
        const auto drawn = rects();
        REQUIRE_FALSE(drawn.empty());
        CHECK(drawn.back() == std::array<float, 4>{10.5F, 25.9F, 44.4F, 7.3F});
    }
    SECTION("the quad the caller holds is not changed, and the count is the count") {
        s.renderer.beginFrame(1280, 720, s.camera);
        s.renderer.setUiOffset(math::Vec2(7.0F, 7.0F));
        s.renderer.submitUi(quad);
        const FrameStats stats = s.renderer.endFrame();
        CHECK(quad.origin.x == 10.5F);
        CHECK(quad.origin.y == 25.9F);
        CHECK(stats.uiQuads == 1);
    }
}

TEST_CASE("A picture quad: the shape's own edge, filled from the picture atlas",
          "[engine][renderer][assets]") {
    installFakeGl();
    Scene s = makeScene();
    const UiQuad picture{
        .origin = math::Vec2(10.0F, 20.0F),
        .size = math::Vec2(12.0F, 12.0F),
        .fill = math::Vec4(1.0F, 1.0F, 1.0F, 1.0F),
        .fillRight = math::Vec4(1.0F, 1.0F, 1.0F, 1.0F),
        .border = math::Vec4(0.3F, 0.9F, 0.8F, 1.0F),
        .borderWidth = 0.5F,
        .cut = math::Vec4(1.8F, 0.0F, 1.8F, 0.0F),
        .source = engine::UiSource::Picture,
        .cell = math::Vec4(0.25F, 0.5F, 0.25F, 0.5F),
    };
    clearRecording();
    s.renderer.beginFrame(1600, 900, s.camera);
    s.renderer.submitUi(picture);
    const FrameStats stats = s.renderer.endFrame();
    REQUIRE(stats.uiQuads == 1);

    SECTION("the source goes up as ui.frag's 2, with the cell, the cuts and the outline") {
        // The order of UiSource is part of the shader's contract.
        STATIC_CHECK(static_cast<int>(engine::UiSource::Picture) == 2);
        const auto only = [](GLint location) {
            const std::vector<UiUpload> uploads = uiUploadsAt(location);
            REQUIRE(uploads.size() == 1);
            return uploads.front().value;
        };
        CHECK(only(kLocUiSource)[0] == 2.0F);
        CHECK(only(kLocUiCell) == std::array<float, 4>{0.25F, 0.5F, 0.25F, 0.5F});
        // The edge is the shape's: the same cuts and outline a plain rectangle would get.
        CHECK(only(kLocUiCut) == std::array<float, 4>{1.8F, 0.0F, 1.8F, 0.0F});
        CHECK(only(kLocUiBorderWidth)[0] == 0.5F);
        CHECK(only(kLocUiFillLeft) == std::array<float, 4>{1.0F, 1.0F, 1.0F, 1.0F});
    }
    SECTION("the picture atlas is on a unit of its own and named to the shader once") {
        const std::vector<UiUpload> samplers = uiUploadsAt(kLocUiPictureMap);
        REQUIRE(samplers.size() == 1);
        CHECK(samplers[0].value[0] == 5.0F);
        CHECK(samplers[0].program == g.uiProgram);
        CHECK(samplers[0].draws == 0); // before the pass's first quad

        const auto heldOn = [](GLenum unit) {
            const auto bind =
                std::ranges::find_if(g.textureBinds.rbegin(), g.textureBinds.rend(),
                                     [unit](const auto& b) { return b.first == unit; });
            REQUIRE(bind != g.textureBinds.rend());
            return bind->second;
        };
        const GLuint pictures = heldOn(GL_TEXTURE5);
        CHECK(g.liveTextures.contains(pictures));
        CHECK(pictures != heldOn(GL_TEXTURE4)); // the font atlas keeps its unit
        // Bound once a frame, not once a quad.
        CHECK(std::ranges::count(g.textureBinds,
                                 std::pair<GLenum, GLuint>{GL_TEXTURE5, pictures}) == 1);
        // Painted pictures are drawn smaller than their cells: read between the texels.
        CHECK(g.minFilters.at(pictures) == GL_LINEAR);
        CHECK(g.magFilters.at(pictures) == GL_LINEAR);
    }
    SECTION("a frame with no picture still names the atlas: the sampler never reads unit 0") {
        clearRecording();
        s.renderer.beginFrame(1600, 900, s.camera);
        (void)s.renderer.endFrame();
        const std::vector<UiUpload> samplers = uiUploadsAt(kLocUiPictureMap);
        REQUIRE(samplers.size() == 1);
        CHECK(samplers[0].value[0] == 5.0F);
    }
}
