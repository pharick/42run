#pragma once

#include "engine/data/image.hpp"

#include <GL/glcorearb.h>

#include <cstdint>

namespace engine {

/** How a texture is read between its texels. */
enum class TextureFilter : std::uint8_t {
    Nearest, // the one texel under the sample: a grid of flat swatches stays flat
    Linear,  // a blend of the four around it: a distance field stays smooth
};

/**
 * An RGB8 Image uploaded as a 2D texture (nearest or linear filtering, clamp to edge). Owns the GL
 * object; moves transfer it. Needs a current GL context.
 */
class Texture {
public:
    explicit Texture(const Image& image, TextureFilter filter = TextureFilter::Nearest);

    ~Texture();

    Texture(const Texture&) = delete;
    Texture(Texture&& other) noexcept;

    Texture& operator=(const Texture&) = delete;
    Texture& operator=(Texture&& other) noexcept;

    /** Binds to texture unit `unit`, an index: 0 means GL_TEXTURE0. */
    void bind(GLuint unit) const;

    [[nodiscard]] GLuint id() const noexcept;
    [[nodiscard]] int width() const noexcept;
    [[nodiscard]] int height() const noexcept;

private:
    /** Deletes the GL object and zeroes the handle and size; a no-op on a moved-from texture. */
    void release() noexcept;

    GLuint id_{0};
    int width_{0};
    int height_{0};
};

} // namespace engine
