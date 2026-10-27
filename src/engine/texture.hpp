#pragma once

#include "engine/bmp.hpp"

#include <GL/glcorearb.h>

namespace engine {

class Texture {
public:
    explicit Texture(const Image& image);

    ~Texture();

    Texture(const Texture&) = delete;
    Texture(Texture&& other) noexcept;

    Texture& operator=(const Texture&) = delete;
    Texture& operator=(Texture&& other) noexcept;

    void bind(GLuint unit) const;

    [[nodiscard]] GLuint id() const;
    [[nodiscard]] int width() const;
    [[nodiscard]] int height() const;

private:
    void release() noexcept;

    GLuint id_{0};
    int width_{0};
    int height_{0};
};

} // namespace engine
