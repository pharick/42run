#include "engine/gpu/render_target.hpp"

#include "engine/gl/gl.hpp"

#include <array>
#include <iostream>

namespace engine {

std::optional<RenderTarget> RenderTarget::create(int width, int height) {
    if (width <= 0 || height <= 0) {
        return std::nullopt;
    }

    RenderTarget rt;
    rt.width_ = width;
    rt.height_ = height;

    GL_CHECK(gl::GenFramebuffers(1, &rt.fbo_));
    GL_CHECK(gl::BindFramebuffer(GL_FRAMEBUFFER, rt.fbo_));

    GL_CHECK(gl::GenTextures(1, &rt.colorTexture_));
    GL_CHECK(gl::BindTexture(GL_TEXTURE_2D, rt.colorTexture_));
    GL_CHECK(gl::TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                            nullptr));
    GL_CHECK(gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR));
    GL_CHECK(gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR));
    GL_CHECK(gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE));
    GL_CHECK(gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE));
    GL_CHECK(gl::FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                                      rt.colorTexture_, 0));

    // The normals: read texel by texel in the post pass, so nearest, like the depth.
    GL_CHECK(gl::GenTextures(1, &rt.normalTexture_));
    GL_CHECK(gl::BindTexture(GL_TEXTURE_2D, rt.normalTexture_));
    GL_CHECK(gl::TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                            nullptr));
    GL_CHECK(gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST));
    GL_CHECK(gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST));
    GL_CHECK(gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE));
    GL_CHECK(gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE));
    GL_CHECK(gl::FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D,
                                      rt.normalTexture_, 0));
    // A fragment shader's two outputs go to the two color textures. The choice is kept by the
    // framebuffer object, so it is made once, and the window's is left alone.
    const std::array<GLenum, 2> buffers{GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
    GL_CHECK(gl::DrawBuffers(static_cast<GLsizei>(buffers.size()), buffers.data()));

    GL_CHECK(gl::GenTextures(1, &rt.depthTexture_));
    GL_CHECK(gl::BindTexture(GL_TEXTURE_2D, rt.depthTexture_));
    GL_CHECK(gl::TexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, width, height, 0,
                            GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr));
    GL_CHECK(gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST));
    GL_CHECK(gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST));
    GL_CHECK(gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE));
    GL_CHECK(gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE));
    GL_CHECK(gl::FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D,
                                      rt.depthTexture_, 0));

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
    : fbo_(other.fbo_), colorTexture_(other.colorTexture_), depthTexture_(other.depthTexture_),
      normalTexture_(other.normalTexture_), width_(other.width_), height_(other.height_) {
    other.fbo_ = 0;
    other.colorTexture_ = 0;
    other.depthTexture_ = 0;
    other.normalTexture_ = 0;
    other.width_ = 0;
    other.height_ = 0;
}

RenderTarget& RenderTarget::operator=(RenderTarget&& other) noexcept {
    if (this != &other) {
        release();

        fbo_ = other.fbo_;
        colorTexture_ = other.colorTexture_;
        depthTexture_ = other.depthTexture_;
        normalTexture_ = other.normalTexture_;
        width_ = other.width_;
        height_ = other.height_;

        other.fbo_ = 0;
        other.colorTexture_ = 0;
        other.depthTexture_ = 0;
        other.normalTexture_ = 0;
        other.width_ = 0;
        other.height_ = 0;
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
    GL_CHECK(gl::ActiveTexture(GL_TEXTURE0 + unit));
    GL_CHECK(gl::BindTexture(GL_TEXTURE_2D, colorTexture_));
}

void RenderTarget::bindDepthTexture(GLuint unit) const {
    GL_CHECK(gl::ActiveTexture(GL_TEXTURE0 + unit));
    GL_CHECK(gl::BindTexture(GL_TEXTURE_2D, depthTexture_));
}

void RenderTarget::bindNormalTexture(GLuint unit) const {
    GL_CHECK(gl::ActiveTexture(GL_TEXTURE0 + unit));
    GL_CHECK(gl::BindTexture(GL_TEXTURE_2D, normalTexture_));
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
