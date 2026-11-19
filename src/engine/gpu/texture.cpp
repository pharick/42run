#include "engine/gpu/texture.hpp"

#include "engine/gl/gl.hpp"

#include <utility>

namespace engine {

Texture::Texture(const Image& image, TextureFilter filter)
    : width_{image.width}, height_{image.height} {
    GL_CHECK(gl::GenTextures(1, &id_));
    GL_CHECK(gl::BindTexture(GL_TEXTURE_2D, id_));
    GL_CHECK(gl::PixelStorei(GL_UNPACK_ALIGNMENT, 1));
    GL_CHECK(gl::TexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, width_, height_, 0, GL_RGB, GL_UNSIGNED_BYTE,
                            image.rgb.data()));
    GL_CHECK(gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                               filter == TextureFilter::Nearest ? GL_NEAREST : GL_LINEAR));
    GL_CHECK(gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER,
                               filter == TextureFilter::Nearest ? GL_NEAREST : GL_LINEAR));
    GL_CHECK(gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE));
    GL_CHECK(gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE));
}

Texture::~Texture() {
    release();
}

Texture::Texture(Texture&& other) noexcept
    : id_{std::exchange(other.id_, 0)}, width_{std::exchange(other.width_, 0)},
      height_{std::exchange(other.height_, 0)} {}

Texture& Texture::operator=(Texture&& other) noexcept {
    if (this != &other) {
        release();

        id_ = std::exchange(other.id_, 0);
        width_ = std::exchange(other.width_, 0);
        height_ = std::exchange(other.height_, 0);
    }
    return *this;
}

void Texture::bind(GLuint unit) const {
    GL_CHECK(gl::ActiveTexture(GL_TEXTURE0 + unit));
    GL_CHECK(gl::BindTexture(GL_TEXTURE_2D, id_));
}

GLuint Texture::id() const noexcept {
    return id_;
}

int Texture::width() const noexcept {
    return width_;
}

int Texture::height() const noexcept {
    return height_;
}

void Texture::release() noexcept {
    if (id_ != 0) {
        GL_CHECK(gl::DeleteTextures(1, &id_));
        id_ = 0;
    }
    width_ = 0;
    height_ = 0;
}

} // namespace engine
