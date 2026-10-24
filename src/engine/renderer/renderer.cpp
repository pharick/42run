#include "engine/renderer/renderer.hpp"

#include "engine/gl/gl.hpp"

#include <algorithm>
#include <iostream>
#include <utility>

namespace engine {

std::optional<Renderer> Renderer::create(const std::filesystem::path& assetRoot) {
    std::optional<ShaderProgram> shaderProgram =
        ShaderProgram::load(assetRoot / "shaders/mesh.vert", assetRoot / "shaders/mesh.frag");
    if (!shaderProgram) {
        std::cerr << "Failed to load shader program\n";
        return std::nullopt;
    }

    const std::optional<Image> paletteImage = loadBmp(assetRoot / "images/palette.bmp");
    if (!paletteImage) {
        std::cerr << "Failed to load palette image\n";
        return std::nullopt;
    }
    Texture paletteTexture(*paletteImage);

    return Renderer{std::move(*shaderProgram), std::move(paletteTexture)};
}

void Renderer::beginFrame(int framebufferWidth, int framebufferHeight, const Camera& camera) {
    shaderProgram_.reloadIfChanged();

    GL_CHECK(gl::Viewport(0, 0, framebufferWidth, framebufferHeight));

    GL_CHECK(gl::ClearColor(clearColor_.x, clearColor_.y, clearColor_.z, 1.0F));
    GL_CHECK(gl::Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT));

    GL_CHECK(gl::Enable(GL_DEPTH_TEST));
    GL_CHECK(gl::Enable(GL_CULL_FACE));

    const float aspectRatio = framebufferHeight > 0 ? static_cast<float>(framebufferWidth) /
                                                          static_cast<float>(framebufferHeight)
                                                    : 1.0F;
    viewProjectionMatrix_ = camera.viewProjection(aspectRatio);

    drawList_.clear();
    lastFrameStats_ = {};
}

void Renderer::submitMesh(const Mesh& mesh, const math::Mat4& modelMatrix) {
    drawList_.push_back({.mesh = &mesh, .modelMatrix = modelMatrix});
    ++lastFrameStats_.submitted;
}

FrameStats Renderer::endFrame() {
    shaderProgram_.use();
    shaderProgram_.setInt("uPalette", 0);
    shaderProgram_.setMat4("uViewProjectionMatrix", viewProjectionMatrix_);
    shaderProgram_.setVec3("uLightDirection", light_.direction);

    paletteTexture_.bind(0);

    std::ranges::sort(drawList_, {}, [](const DrawItem& item) { return item.mesh->vao(); });

    GLuint boundVao{0};
    for (const DrawItem& item : drawList_) {
        if (item.mesh->vao() != boundVao) {
            boundVao = item.mesh->vao();
            GL_CHECK(gl::BindVertexArray(boundVao));
            ++lastFrameStats_.vaoBinds;
        }

        const math::Mat4 normalMatrix = math::normalMatrix(item.modelMatrix);
        shaderProgram_.setMat4("uModelMatrix", item.modelMatrix);
        shaderProgram_.setMat4("uNormalMatrix", normalMatrix);

        GL_CHECK(gl::DrawElements(GL_TRIANGLES, item.mesh->indexCount(), GL_UNSIGNED_INT, nullptr));
        ++lastFrameStats_.drawCalls;
    }

    GL_CHECK(gl::BindVertexArray(0));

    return lastFrameStats_;
}

const FrameStats& Renderer::lastFrameStats() const noexcept {
    return lastFrameStats_;
}

Renderer::Renderer(ShaderProgram shaderProgram, Texture paletteTexture)
    : shaderProgram_(std::move(shaderProgram)), paletteTexture_(std::move(paletteTexture)) {}

void Renderer::setClearColor(const math::Vec3& color) noexcept {
    clearColor_ = color;
}

void Renderer::setLight(const DirectionalLight& light) noexcept {
    light_ = light;
}

} // namespace engine
