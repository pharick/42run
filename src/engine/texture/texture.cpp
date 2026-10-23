#include "engine/texture/texture.hpp"

#include "engine/gl/gl.hpp"

namespace engine {

Texture::Texture(const Image& image) : width_(image.width), height_(image.height) {
    GL_CHECK(gl::GenTextures(1, &id_));
    GL_CHECK(gl::BindTexture(GL_TEXTURE_2D, id_));
    GL_CHECK(gl::PixelStorei(GL_UNPACK_ALIGNMENT, 1));
    GL_CHECK(gl::TexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, width_, height_, 0, GL_RGB, GL_UNSIGNED_BYTE,
                            image.rgb.data()));
    GL_CHECK(gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST));
    GL_CHECK(gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST));
    GL_CHECK(gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE));
    GL_CHECK(gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE));
}

Texture::~Texture() {
    if (id_ != 0) {
        GL_CHECK(gl::DeleteTextures(1, &id_));
    }
}

Texture::Texture(Texture&& other) noexcept
    : id_(other.id_), width_(other.width_), height_(other.height_) {
    other.id_ = 0;
    other.width_ = 0;
    other.height_ = 0;
}

Texture& Texture::operator=(Texture&& other) noexcept {
    if (this != &other) {
        if (id_ != 0) {
            GL_CHECK(gl::DeleteTextures(1, &id_));
        }
        id_ = other.id_;
        width_ = other.width_;
        height_ = other.height_;
        other.id_ = 0;
        other.width_ = 0;
        other.height_ = 0;
    }
    return *this;
}

void Texture::bind(GLuint unit) const {
    GL_CHECK(gl::ActiveTexture(GL_TEXTURE0 + unit));
    GL_CHECK(gl::BindTexture(GL_TEXTURE_2D, id_));
}

[[nodiscard]] GLuint Texture::id() const {
    return id_;
}

[[nodiscard]] int Texture::width() const {
    return width_;
}

[[nodiscard]] int Texture::height() const {
    return height_;
}

} // namespace engine
