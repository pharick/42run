#include "engine/gpu/render_target.hpp"

#include "engine/gl/gl.hpp"

#include <array>
#include <iostream>
#include <utility>

namespace engine {

namespace {

/** One texture of a target: its pixel layout, how it is sampled, and where it is attached. */
struct Attachment {
    GLenum point;         // GL_COLOR_ATTACHMENTn or GL_DEPTH_ATTACHMENT
    GLint internalFormat; // how the GPU stores a pixel
    GLenum format;        // the channels
    GLenum type;          // one channel's type
    GLint filter;         // GL_LINEAR or GL_NEAREST, both ways
};

/**
 * Creates a `width` x `height` texture, clamped at its edges, and attaches it to the bound
 * framebuffer. Returns its name; leaves it bound to the active texture unit.
 */
GLuint attachTexture(const Attachment& attachment, int width, int height) {
    GLuint texture{};
    GL_CHECK(gl::GenTextures(1, &texture));
    GL_CHECK(gl::BindTexture(GL_TEXTURE_2D, texture));
    GL_CHECK(gl::TexImage2D(GL_TEXTURE_2D, 0, attachment.internalFormat, width, height, 0,
                            attachment.format, attachment.type, nullptr));
    GL_CHECK(gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, attachment.filter));
    GL_CHECK(gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, attachment.filter));
    GL_CHECK(gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE));
    GL_CHECK(gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE));
    GL_CHECK(gl::FramebufferTexture2D(GL_FRAMEBUFFER, attachment.point, GL_TEXTURE_2D, texture, 0));
    return texture;
}

/** Binds `texture` to texture unit `unit`, an index. */
void bindTexture(GLuint unit, GLuint texture) {
    GL_CHECK(gl::ActiveTexture(GL_TEXTURE0 + unit));
    GL_CHECK(gl::BindTexture(GL_TEXTURE_2D, texture));
}

} // namespace

std::optional<RenderTarget> RenderTarget::create(int width, int height) {
    if (width <= 0 || height <= 0) {
        return std::nullopt;
    }

    RenderTarget rt;
    rt.width_ = width;
    rt.height_ = height;

    GL_CHECK(gl::GenFramebuffers(1, &rt.fbo_));
    GL_CHECK(gl::BindFramebuffer(GL_FRAMEBUFFER, rt.fbo_));

    rt.colorTexture_ = attachTexture({.point = GL_COLOR_ATTACHMENT0,
                                      .internalFormat = GL_RGBA8,
                                      .format = GL_RGBA,
                                      .type = GL_UNSIGNED_BYTE,
                                      .filter = GL_LINEAR},
                                     width, height);
    // The normals: read texel by texel in the post pass, so nearest, like the depth.
    rt.normalTexture_ = attachTexture({.point = GL_COLOR_ATTACHMENT1,
                                       .internalFormat = GL_RGBA8,
                                       .format = GL_RGBA,
                                       .type = GL_UNSIGNED_BYTE,
                                       .filter = GL_NEAREST},
                                      width, height);
    // A fragment shader's two outputs go to the two color textures. The choice is kept by the
    // framebuffer object, so it is made once, and the window's is left alone.
    const std::array<GLenum, 2> buffers{GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
    GL_CHECK(gl::DrawBuffers(static_cast<GLsizei>(buffers.size()), buffers.data()));

    rt.depthTexture_ = attachTexture({.point = GL_DEPTH_ATTACHMENT,
                                      .internalFormat = GL_DEPTH_COMPONENT24,
                                      .format = GL_DEPTH_COMPONENT,
                                      .type = GL_UNSIGNED_INT,
                                      .filter = GL_NEAREST},
                                     width, height);

    const GLenum status = gl::CheckFramebufferStatus(GL_FRAMEBUFFER);
    GL_CHECK(gl::BindFramebuffer(GL_FRAMEBUFFER, 0));
    if (status != GL_FRAMEBUFFER_COMPLETE) {
        std::cerr << "renderer: framebuffer incomplete (0x" << std::hex << status << std::dec
                  << ")\n";
        return std::nullopt; // rt's destructor releases the objects
    }

    return rt;
}

RenderTarget::~RenderTarget() {
    release();
}

RenderTarget::RenderTarget(RenderTarget&& other) noexcept
    : fbo_{std::exchange(other.fbo_, 0)}, colorTexture_{std::exchange(other.colorTexture_, 0)},
      depthTexture_{std::exchange(other.depthTexture_, 0)},
      normalTexture_{std::exchange(other.normalTexture_, 0)},
      width_{std::exchange(other.width_, 0)}, height_{std::exchange(other.height_, 0)} {}

RenderTarget& RenderTarget::operator=(RenderTarget&& other) noexcept {
    if (this != &other) {
        release();

        fbo_ = std::exchange(other.fbo_, 0);
        colorTexture_ = std::exchange(other.colorTexture_, 0);
        depthTexture_ = std::exchange(other.depthTexture_, 0);
        normalTexture_ = std::exchange(other.normalTexture_, 0);
        width_ = std::exchange(other.width_, 0);
        height_ = std::exchange(other.height_, 0);
    }
    return *this;
}

void RenderTarget::bind() const {
    GL_CHECK(gl::BindFramebuffer(GL_FRAMEBUFFER, fbo_));
}

void RenderTarget::bindDefault() {
    GL_CHECK(gl::BindFramebuffer(GL_FRAMEBUFFER, 0));
}

void RenderTarget::bindColorTexture(GLuint unit) const {
    bindTexture(unit, colorTexture_);
}

void RenderTarget::bindDepthTexture(GLuint unit) const {
    bindTexture(unit, depthTexture_);
}

void RenderTarget::bindNormalTexture(GLuint unit) const {
    bindTexture(unit, normalTexture_);
}

GLuint RenderTarget::colorTexture() const noexcept {
    return colorTexture_;
}

GLuint RenderTarget::depthTexture() const noexcept {
    return depthTexture_;
}

GLuint RenderTarget::normalTexture() const noexcept {
    return normalTexture_;
}

int RenderTarget::width() const noexcept {
    return width_;
}

int RenderTarget::height() const noexcept {
    return height_;
}

void RenderTarget::release() noexcept {
    if (fbo_ != 0) {
        GL_CHECK(gl::DeleteFramebuffers(1, &fbo_));
        fbo_ = 0;
    }
    if (colorTexture_ != 0) {
        GL_CHECK(gl::DeleteTextures(1, &colorTexture_));
        colorTexture_ = 0;
    }
    if (depthTexture_ != 0) {
        GL_CHECK(gl::DeleteTextures(1, &depthTexture_));
        depthTexture_ = 0;
    }
    if (normalTexture_ != 0) {
        GL_CHECK(gl::DeleteTextures(1, &normalTexture_));
        normalTexture_ = 0;
    }
    width_ = 0;
    height_ = 0;
}

} // namespace engine
