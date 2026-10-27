#pragma once

#include "engine/camera.hpp"
#include "engine/lighting.hpp"
#include "engine/math/mat4.hpp"
#include "engine/math/vec.hpp"
#include "engine/mesh.hpp"
#include "engine/shader.hpp"
#include "engine/texture.hpp"

#include <filesystem>
#include <optional>
#include <span>
#include <vector>

namespace engine {

struct FrameStats {
    int submitted{};
    int drawCalls{};
    int vaoBinds{};
    int wireframes{};
    int hudElements{};
};

class Renderer {
public:
    static constexpr int kDefaultDrawListCapacity{1024};
    static constexpr float kHudHeight{100.0F}; // virtual canvas: 100 units high, 100 * aspect wide

    [[nodiscard]] static std::optional<Renderer> create(const std::filesystem::path& assetRoot);

    Renderer(const Renderer&) = delete;
    Renderer(Renderer&&) noexcept = default;

    Renderer& operator=(const Renderer&) = delete;
    Renderer& operator=(Renderer&&) noexcept = default;

    ~Renderer() = default;

    void beginFrame(int framebufferWidth, int framebufferHeight, const Camera& camera);
    void submitMesh(const Mesh& mesh, const math::Mat4& modelMatrix);
    void submitWireframe(const Mesh& mesh, const math::Mat4& modelMatrix);
    void submitHud(const Mesh& mesh, const math::Mat4& modelMatrix);
    FrameStats endFrame();

    [[nodiscard]] const FrameStats& lastFrameStats() const noexcept;
    [[nodiscard]] float hudWidth() const noexcept;

    void setClearColor(const math::Vec3& color) noexcept;
    void setLight(const DirectionalLight& light) noexcept;

private:
    struct DrawItem {
        const Mesh* mesh{};
        math::Mat4 modelMatrix;
    };

    Renderer(ShaderProgram shaderProgram, Texture paletteTexture);

    void drawList(std::span<const DrawItem> items, GLuint& boundVao);

    ShaderProgram shaderProgram_;
    Texture paletteTexture_;
    math::Mat4 viewProjectionMatrix_{math::Mat4::identity()};
    std::vector<DrawItem> drawList_;
    std::vector<DrawItem> wireframeList_;
    std::vector<DrawItem> hudList_;
    FrameStats lastFrameStats_{};
    math::Vec3 clearColor_{math::Vec3(0.16F, 0.17F, 0.20F)};
    DirectionalLight light_{kDefaultLight};
    float aspectRatio_{1.0F};
};

} // namespace engine
