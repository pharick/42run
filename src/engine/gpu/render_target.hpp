#pragma once

#include <GL/glcorearb.h>

#include <optional>

namespace engine {

/**
 * An off-screen target: a framebuffer with an RGBA8 color texture, an RGBA8 normal texture and
 * a 24-bit depth texture of one size. A shader drawing into it writes the color at location 0
 * and the surface's normal at location 1. Owns the GL objects; moves transfer them. Needs a
 * current GL context.
 */
class RenderTarget {
public:
    /**
     * Creates the target at `width` x `height` pixels, both > 0; prints the reason and returns
     * nullopt when the framebuffer is not complete.
     */
    [[nodiscard]] static std::optional<RenderTarget> create(int width, int height);

    ~RenderTarget();

    RenderTarget(const RenderTarget&) = delete;
    RenderTarget(RenderTarget&& other) noexcept;

    RenderTarget& operator=(const RenderTarget&) = delete;
    RenderTarget& operator=(RenderTarget&& other) noexcept;

    /** Makes this the draw target; the caller sets the viewport. */
    void bind() const;
    /** Makes the window the draw target again. */
    static void bindDefault();
    /** Binds the color texture to texture unit `unit`, an index: 0 means GL_TEXTURE0. */
    void bindColorTexture(GLuint unit) const;
    /** Binds the depth texture to texture unit `unit`, an index. */
    void bindDepthTexture(GLuint unit) const;
    /** Binds the normal texture to texture unit `unit`, an index. */
    void bindNormalTexture(GLuint unit) const;

    [[nodiscard]] GLuint colorTexture() const noexcept;
    [[nodiscard]] GLuint depthTexture() const noexcept;
    [[nodiscard]] GLuint normalTexture() const noexcept;
    [[nodiscard]] int width() const noexcept;
    [[nodiscard]] int height() const noexcept;

private:
    RenderTarget() = default;

    /** Releases the GL objects if they exist. Safe to call multiple times. */
    void release() noexcept;

    GLuint fbo_{};
    GLuint colorTexture_{};
    GLuint depthTexture_{};
    GLuint normalTexture_{};
    int width_{};
    int height_{};
};

} // namespace engine
