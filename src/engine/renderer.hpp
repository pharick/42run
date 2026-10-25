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
#include <vector>

namespace engine {

struct FrameStats {
    int submitted{};
    int drawCalls{};
    int vaoBinds{};
    int wireframes{};
};

class Renderer {
public:
    constexpr static int kDefaultDrawListCapacity{1024};

    [[nodiscard]] static std::optional<Renderer> create(const std::filesystem::path& assetRoot);

    Renderer(const Renderer&) = delete;
    Renderer(Renderer&&) noexcept = default;

    Renderer& operator=(const Renderer&) = delete;
    Renderer& operator=(Renderer&&) noexcept = default;

    ~Renderer() = default;

    void beginFrame(int framebufferWidth, int framebufferHeight, const Camera& camera);
    void submitMesh(const Mesh& mesh, const math::Mat4& modelMatrix);
    void submitWireframe(const Mesh& mesh, const math::Mat4& modelMatrix);
    FrameStats endFrame();

    [[nodiscard]] const FrameStats& lastFrameStats() const noexcept;

    void setClearColor(const math::Vec3& color) noexcept;
    void setLight(const DirectionalLight& light) noexcept;

private:
    struct DrawItem {
        const Mesh* mesh{};
        math::Mat4 modelMatrix;
    };

    Renderer(ShaderProgram shaderProgram, Texture paletteTexture);

    ShaderProgram shaderProgram_;
    Texture paletteTexture_;
    math::Mat4 viewProjectionMatrix_{math::Mat4::identity()};
    std::vector<DrawItem> drawList_;
    std::vector<DrawItem> wireframeList_;
    FrameStats lastFrameStats_{};
    math::Vec3 clearColor_{.x = 0.16F, .y = 0.17F, .z = 0.20F};
    DirectionalLight light_{kDefaultLight};
};

} // namespace engine
