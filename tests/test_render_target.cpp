// M4.6: engine::RenderTarget, the off-screen target the scene is drawn into, through a scripted
// fake GL table: what it creates and attaches, what it does when the driver says the framebuffer
// is not complete, and that it owns its GL objects across moves. M4.6f: a second color texture
// for the surface normals, and the draw buffers that send a shader's two outputs to the two.

#include "engine/gl/gl.hpp"
#include "engine/gpu/render_target.hpp"
#include "support/capture_stderr.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <cstdlib>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

using engine::RenderTarget;

namespace {

// One glTexImage2D call.
struct TexImage {
    GLuint texture;
    GLint internalFormat;
    GLsizei width;
    GLsizei height;
    GLenum format;
    GLenum type;
    bool hasPixels;
};

// One glFramebufferTexture2D call.
struct Attachment {
    GLuint framebuffer; // bound when it was attached
    GLenum attachment;
    GLuint texture;
    GLint level;
};

struct FakeGl {
    GLuint nextId{1};
    std::set<GLuint> liveFramebuffers;
    std::set<GLuint> liveTextures;
    GLuint boundFramebuffer{0}; // 0 is the window
    GLuint boundTexture{0};
    GLenum activeUnit{GL_TEXTURE0};        // the last ActiveTexture
    std::map<GLenum, GLuint> unitTextures; // what each unit's GL_TEXTURE_2D holds
    std::vector<GLenum> bindTargets;       // the target of every BindTexture
    std::vector<TexImage> images;
    std::vector<Attachment> attachments;
    std::map<GLuint, std::vector<GLenum>> drawBuffers; // framebuffer -> its DrawBuffers list
    int drawBufferCalls{0};
    std::map<GLuint, std::map<GLenum, GLint>> params; // texture -> pname -> value
    GLenum status{GL_FRAMEBUFFER_COMPLETE};           // what CheckFramebufferStatus answers
    int statusChecks{0};
    GLuint checkedFramebuffer{0}; // bound at the last status check
    int staleDeletes{0};          // a delete of a non-zero name that was not alive
};

// Test fixture, reset by installFakeGl(). Two suppressions, one per line, so clang-format
// cannot wrap a marker away from the declaration it applies to.
// NOLINTBEGIN(cppcoreguidelines-avoid-non-const-global-variables)
// NOLINTBEGIN(bugprone-throwing-static-initialization)
FakeGl g;
// NOLINTEND(bugprone-throwing-static-initialization)
// NOLINTEND(cppcoreguidelines-avoid-non-const-global-variables)

void genIds(GLsizei n, GLuint* ids, std::set<GLuint>& live) {
    for (GLsizei i = 0; i < n; ++i) {
        ids[i] = g.nextId++;
        live.insert(ids[i]);
    }
}
// GL ignores a delete of 0 and of a name that is not an object; the second is counted, because
// here it means an object was deleted twice.
void deleteIds(GLsizei n, const GLuint* ids, std::set<GLuint>& live) {
    for (GLsizei i = 0; i < n; ++i) {
        if (ids[i] == 0) {
            continue;
        }
        g.staleDeletes += live.erase(ids[i]) == 0 ? 1 : 0;
    }
}

void APIENTRY fakeGenFramebuffers(GLsizei n, GLuint* framebuffers) {
    genIds(n, framebuffers, g.liveFramebuffers);
}
void APIENTRY fakeDeleteFramebuffers(GLsizei n, const GLuint* framebuffers) {
    deleteIds(n, framebuffers, g.liveFramebuffers);
}
void APIENTRY fakeBindFramebuffer(GLenum /*target*/, GLuint framebuffer) {
    g.boundFramebuffer = framebuffer;
}
void APIENTRY fakeGenTextures(GLsizei n, GLuint* textures) {
    genIds(n, textures, g.liveTextures);
}
void APIENTRY fakeDeleteTextures(GLsizei n, const GLuint* textures) {
    deleteIds(n, textures, g.liveTextures);
}
void APIENTRY fakeActiveTexture(GLenum unit) {
    g.activeUnit = unit;
}
void APIENTRY fakeBindTexture(GLenum target, GLuint texture) {
    g.boundTexture = texture;
    g.unitTextures[g.activeUnit] = texture;
    g.bindTargets.push_back(target);
}
void APIENTRY fakeTexImage2D(GLenum /*target*/, GLint /*level*/, GLint internalFormat,
                             GLsizei width, GLsizei height, GLint /*border*/, GLenum format,
                             GLenum type, const void* pixels) {
    g.images.push_back({.texture = g.boundTexture,
                        .internalFormat = internalFormat,
                        .width = width,
                        .height = height,
                        .format = format,
                        .type = type,
                        .hasPixels = pixels != nullptr});
}
void APIENTRY fakeTexParameteri(GLenum /*target*/, GLenum pname, GLint param) {
    g.params[g.boundTexture][pname] = param;
}
void APIENTRY fakeFramebufferTexture2D(GLenum /*target*/, GLenum attachment, GLenum /*textarget*/,
                                       GLuint texture, GLint level) {
    g.attachments.push_back({.framebuffer = g.boundFramebuffer,
                             .attachment = attachment,
                             .texture = texture,
                             .level = level});
}
void APIENTRY fakeDrawBuffers(GLsizei n, const GLenum* buffers) {
    ++g.drawBufferCalls;
    g.drawBuffers[g.boundFramebuffer] = std::vector<GLenum>(buffers, buffers + n);
}
GLenum APIENTRY fakeCheckFramebufferStatus(GLenum /*target*/) {
    ++g.statusChecks;
    g.checkedFramebuffer = g.boundFramebuffer;
    return g.status;
}
GLenum APIENTRY fakeGetError() {
    return GL_NO_ERROR; // GL_CHECK drains this in Debug builds
}

void installFakeGl() {
    g = FakeGl{};
    gl::GenFramebuffers = &fakeGenFramebuffers;
    gl::DeleteFramebuffers = &fakeDeleteFramebuffers;
    gl::BindFramebuffer = &fakeBindFramebuffer;
    gl::GenTextures = &fakeGenTextures;
    gl::DeleteTextures = &fakeDeleteTextures;
    gl::ActiveTexture = &fakeActiveTexture;
    gl::BindTexture = &fakeBindTexture;
    gl::TexImage2D = &fakeTexImage2D;
    gl::TexParameteri = &fakeTexParameteri;
    gl::FramebufferTexture2D = &fakeFramebufferTexture2D;
    gl::DrawBuffers = &fakeDrawBuffers;
    gl::CheckFramebufferStatus = &fakeCheckFramebufferStatus;
    gl::GetError = &fakeGetError;
}

// RenderTarget::create or a failed test; the abort keeps clang-tidy's optional-access analysis
// satisfied for a move-only type with no default constructor.
RenderTarget made(int width, int height) {
    std::optional<RenderTarget> target = RenderTarget::create(width, height);
    REQUIRE(target.has_value());
    if (!target) {
        std::abort();
    }
    return std::move(*target);
}

const TexImage* imageOf(GLuint texture) {
    for (const TexImage& image : g.images) {
        if (image.texture == texture) {
            return &image;
        }
    }
    return nullptr;
}

// The value a texture parameter was set to, or -1 when it never was.
GLint paramOf(GLuint texture, GLenum pname) {
    const auto tex = g.params.find(texture);
    if (tex == g.params.end()) {
        return -1;
    }
    const auto value = tex->second.find(pname);
    return value == tex->second.end() ? -1 : value->second;
}

} // namespace

TEST_CASE("RenderTarget::create builds a framebuffer over a color, a normal and a depth texture",
          "[engine][render_target]") {
    installFakeGl();
    {
        const RenderTarget target = made(1280, 720);
        CHECK(target.width() == 1280);
        CHECK(target.height() == 720);
        REQUIRE(g.liveFramebuffers.size() == 1);
        REQUIRE(g.liveTextures.size() == 3);
        CHECK(target.colorTexture() != 0);
        CHECK(target.depthTexture() != 0);
        CHECK(target.normalTexture() != 0);
        CHECK(target.colorTexture() != target.depthTexture());
        CHECK(g.liveTextures == std::set<GLuint>{target.colorTexture(), target.depthTexture(),
                                                 target.normalTexture()});
        const GLuint fbo = *g.liveFramebuffers.begin();

        SECTION("the color texture is RGBA8 at the target's size, with no pixels to upload") {
            const TexImage* color = imageOf(target.colorTexture());
            REQUIRE(color != nullptr);
            CHECK(color->internalFormat == GL_RGBA8);
            CHECK(color->format == GL_RGBA);
            CHECK(color->type == GL_UNSIGNED_BYTE);
            CHECK(color->width == 1280);
            CHECK(color->height == 720);
            CHECK_FALSE(color->hasPixels);
        }
        SECTION("the normal texture is RGBA8 at the same size: half a degree is plenty") {
            const TexImage* normal = imageOf(target.normalTexture());
            REQUIRE(normal != nullptr);
            CHECK(normal->internalFormat == GL_RGBA8);
            CHECK(normal->format == GL_RGBA);
            CHECK(normal->type == GL_UNSIGNED_BYTE);
            CHECK(normal->width == 1280);
            CHECK(normal->height == 720);
            CHECK_FALSE(normal->hasPixels);
            // Compared texel against texel in the post pass, never blended between two: a
            // blend of two normals at an edge would be a third direction.
            CHECK(paramOf(target.normalTexture(), GL_TEXTURE_MIN_FILTER) == GL_NEAREST);
            CHECK(paramOf(target.normalTexture(), GL_TEXTURE_MAG_FILTER) == GL_NEAREST);
            CHECK(paramOf(target.normalTexture(), GL_TEXTURE_WRAP_S) == GL_CLAMP_TO_EDGE);
            CHECK(paramOf(target.normalTexture(), GL_TEXTURE_WRAP_T) == GL_CLAMP_TO_EDGE);
        }
        SECTION("a shader's two outputs go to the two color textures, chosen once") {
            // The framebuffer keeps the choice, so one call at creation, with it bound.
            CHECK(g.drawBufferCalls == 1);
            REQUIRE(g.drawBuffers.contains(fbo));
            CHECK(g.drawBuffers.at(fbo) ==
                  std::vector<GLenum>{GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1});
            CHECK_FALSE(g.drawBuffers.contains(0)); // the window's is left alone
        }
        SECTION("the depth texture is 24-bit depth at the same size") {
            const TexImage* depth = imageOf(target.depthTexture());
            REQUIRE(depth != nullptr);
            CHECK(depth->internalFormat == GL_DEPTH_COMPONENT24);
            CHECK(depth->format == GL_DEPTH_COMPONENT);
            CHECK(depth->width == 1280);
            CHECK(depth->height == 720);
            CHECK_FALSE(depth->hasPixels);
        }
        SECTION("both textures can be sampled: filters without mipmaps, edges clamped") {
            // A new texture's minification filter is GL_NEAREST_MIPMAP_LINEAR. With one level
            // the texture is then incomplete, and a sampler reads black with no GL error. The
            // post pass samples the color now and the depth for the outline later.
            for (const GLuint texture : {target.colorTexture(), target.depthTexture()}) {
                INFO((texture == target.colorTexture() ? "color" : "depth"));
                const GLint minFilter = paramOf(texture, GL_TEXTURE_MIN_FILTER);
                const GLint magFilter = paramOf(texture, GL_TEXTURE_MAG_FILTER);
                CHECK((minFilter == GL_NEAREST || minFilter == GL_LINEAR));
                CHECK((magFilter == GL_NEAREST || magFilter == GL_LINEAR));
                // A neighbour tap at the screen's edge must not wrap to the other side.
                CHECK(paramOf(texture, GL_TEXTURE_WRAP_S) == GL_CLAMP_TO_EDGE);
                CHECK(paramOf(texture, GL_TEXTURE_WRAP_T) == GL_CLAMP_TO_EDGE);
            }
            // Depth is compared across neighbours, never blended between them.
            CHECK(paramOf(target.depthTexture(), GL_TEXTURE_MIN_FILTER) == GL_NEAREST);
            CHECK(paramOf(target.depthTexture(), GL_TEXTURE_MAG_FILTER) == GL_NEAREST);
        }
        SECTION("each is attached to the new framebuffer at level 0, and the status is checked") {
            REQUIRE(g.attachments.size() == 3);
            const auto attached = [&](GLenum point) {
                for (const Attachment& a : g.attachments) {
                    if (a.attachment == point) {
                        return a;
                    }
                }
                return Attachment{};
            };
            const Attachment color = attached(GL_COLOR_ATTACHMENT0);
            const Attachment depth = attached(GL_DEPTH_ATTACHMENT);
            const Attachment normal = attached(GL_COLOR_ATTACHMENT1);
            CHECK(color.texture == target.colorTexture());
            CHECK(depth.texture == target.depthTexture());
            CHECK(normal.texture == target.normalTexture());
            CHECK(color.framebuffer == fbo);
            CHECK(depth.framebuffer == fbo);
            CHECK(normal.framebuffer == fbo);
            CHECK(color.level == 0);
            CHECK(depth.level == 0);
            CHECK(normal.level == 0);
            CHECK(g.statusChecks == 1);
            CHECK(g.checkedFramebuffer == fbo); // after the attachments, on this framebuffer
        }
        SECTION("create leaves the window as the draw target") {
            CHECK(g.boundFramebuffer == 0);
        }
        SECTION("bind makes it the draw target, bindDefault the window again") {
            target.bind();
            CHECK(g.boundFramebuffer == fbo);
            RenderTarget::bindDefault();
            CHECK(g.boundFramebuffer == 0);
        }
    }
    // The destructor released all three objects, each once.
    CHECK(g.liveFramebuffers.empty());
    CHECK(g.liveTextures.empty());
    CHECK(g.staleDeletes == 0);
}

TEST_CASE("RenderTarget::create refuses a size it cannot build", "[engine][render_target]") {
    installFakeGl();
    const CaptureStderr err;
    // A minimised window reports 0 x 0: an attachment of that size makes no framebuffer.
    CHECK_FALSE(RenderTarget::create(0, 720).has_value());
    CHECK_FALSE(RenderTarget::create(1280, 0).has_value());
    CHECK_FALSE(RenderTarget::create(0, 0).has_value());
    CHECK_FALSE(RenderTarget::create(-1, 720).has_value());
    CHECK(g.liveFramebuffers.empty()); // nothing was created to refuse it
    CHECK(g.liveTextures.empty());
    CHECK(g.images.empty());
    CHECK(g.boundFramebuffer == 0);
}

TEST_CASE("RenderTarget::create reports an incomplete framebuffer and cleans up",
          "[engine][render_target]") {
    installFakeGl();
    g.status = GL_FRAMEBUFFER_INCOMPLETE_ATTACHMENT;
    const CaptureStderr err;
    CHECK_FALSE(RenderTarget::create(640, 360).has_value());

    // One line on stderr, in the house format: "<source>: <message>", lower-case, no period.
    const std::string printed = err.str();
    INFO("stderr: '" << printed << "'");
    CHECK(printed.find("framebuffer") != std::string::npos);
    CHECK(printed.find(": ") != std::string::npos);
    CHECK_FALSE(printed.empty());
    if (!printed.empty()) {
        CHECK(printed.back() == '\n');
        CHECK(printed.find('\n') == printed.size() - 1); // one line
    }

    // Nothing leaks, nothing is deleted twice, and the window is the draw target again: the
    // caller goes on drawing without a target, and must not draw into a dead framebuffer.
    CHECK(g.liveFramebuffers.empty());
    CHECK(g.liveTextures.empty());
    CHECK(g.staleDeletes == 0);
    CHECK(g.boundFramebuffer == 0);
}

TEST_CASE("RenderTarget owns its GL objects across moves", "[engine][render_target]") {
    installFakeGl();
    RenderTarget a = made(800, 600);
    const GLuint color = a.colorTexture();
    const GLuint depth = a.depthTexture();
    const GLuint normal = a.normalTexture();
    const std::set<GLuint> framebuffers = g.liveFramebuffers;

    SECTION("move construction transfers them and empties the source") {
        const RenderTarget b(std::move(a));
        CHECK(b.colorTexture() == color);
        CHECK(b.depthTexture() == depth);
        CHECK(b.normalTexture() == normal);
        CHECK(b.width() == 800);
        CHECK(b.height() == 600);
        CHECK(a.colorTexture() == 0);  // NOLINT(bugprone-use-after-move): the point of the test
        CHECK(a.depthTexture() == 0);  // NOLINT(bugprone-use-after-move)
        CHECK(a.normalTexture() == 0); // NOLINT(bugprone-use-after-move)
        CHECK(a.width() == 0);         // NOLINT(bugprone-use-after-move)
        CHECK(a.height() == 0);        // NOLINT(bugprone-use-after-move)
        CHECK(g.liveFramebuffers == framebuffers); // nothing created, nothing deleted
        CHECK(g.liveTextures == std::set<GLuint>{color, depth, normal});
    }
    SECTION("move assignment releases the target's own objects first") {
        RenderTarget c = made(320, 240);
        CHECK(g.liveFramebuffers.size() == 2);
        CHECK(g.liveTextures.size() == 6);
        c = std::move(a);
        CHECK(c.colorTexture() == color);
        CHECK(c.depthTexture() == depth);
        CHECK(c.normalTexture() == normal);
        CHECK(c.width() == 800);
        CHECK(g.liveFramebuffers == framebuffers); // c's old framebuffer is gone
        CHECK(g.liveTextures == std::set<GLuint>{color, depth, normal});
    }
    SECTION("a resize is a new target assigned over the old one: no object left behind") {
        // What Renderer::beginFrame does when the window changes size.
        a = made(1600, 900);
        CHECK(a.width() == 1600);
        CHECK(a.height() == 900);
        CHECK(g.liveFramebuffers.size() == 1);
        CHECK(g.liveTextures.size() == 3);
        CHECK(a.colorTexture() != color);
    }
    CHECK(g.staleDeletes == 0);
}

TEST_CASE("A moved-from RenderTarget deletes nothing", "[engine][render_target]") {
    installFakeGl();
    {
        RenderTarget a = made(64, 64);
        const RenderTarget b(std::move(a));
        CHECK(g.liveFramebuffers.size() == 1);
    }
    CHECK(g.liveFramebuffers.empty());
    CHECK(g.liveTextures.empty());
    CHECK(g.staleDeletes == 0);
}

// ------------------------------------------------------------------ the textures as samplers
// M4.19f: the post pass binds the two textures through the target, as it binds an image through
// Texture::bind, in place of raw GL calls with the target's ids.
TEST_CASE("RenderTarget binds its color, depth and normal texture to the unit it is given",
          "[engine][render_target]") {
    installFakeGl();
    const RenderTarget target = made(320, 200);
    g.unitTextures.clear();
    g.bindTargets.clear();

    SECTION("each texture lands on its own unit, as a 2D texture") {
        target.bindColorTexture(2);
        target.bindDepthTexture(3);
        target.bindNormalTexture(7);
        CHECK(g.unitTextures == std::map<GLenum, GLuint>{{GL_TEXTURE2, target.colorTexture()},
                                                         {GL_TEXTURE3, target.depthTexture()},
                                                         {GL_TEXTURE7, target.normalTexture()}});
        CHECK(g.bindTargets == std::vector<GLenum>{GL_TEXTURE_2D, GL_TEXTURE_2D, GL_TEXTURE_2D});
    }
    SECTION("the unit is an index: 0 is GL_TEXTURE0") {
        target.bindDepthTexture(0);
        CHECK(g.unitTextures == std::map<GLenum, GLuint>{{GL_TEXTURE0, target.depthTexture()}});
        target.bindColorTexture(7);
        CHECK(g.unitTextures.at(GL_TEXTURE0 + 7) == target.colorTexture());
        CHECK(g.unitTextures.at(GL_TEXTURE0) == target.depthTexture()); // the other unit is kept
    }
    SECTION("binding a texture leaves the draw target and the objects alone") {
        target.bind();
        const GLuint framebuffer = g.boundFramebuffer;
        target.bindColorTexture(2);
        target.bindDepthTexture(3);
        target.bindNormalTexture(7);
        CHECK(g.boundFramebuffer == framebuffer);
        CHECK(g.liveTextures.size() == 3);
        CHECK(g.liveFramebuffers.size() == 1);
        CHECK(g.images.size() == 3);   // no storage is made again
        CHECK(g.drawBufferCalls == 1); // nor the draw buffers chosen again
    }
    SECTION("a target that took over another's objects binds those") {
        RenderTarget first = made(64, 64);
        const GLuint color = first.colorTexture();
        const GLuint depth = first.depthTexture();
        const RenderTarget second(std::move(first));
        g.unitTextures.clear();
        second.bindColorTexture(2);
        second.bindDepthTexture(3);
        CHECK(g.unitTextures.at(GL_TEXTURE2) == color);
        CHECK(g.unitTextures.at(GL_TEXTURE3) == depth);
    }
}
