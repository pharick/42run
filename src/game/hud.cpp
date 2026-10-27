#include "game/hud.hpp"

#include "engine/math/transform.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <string>
#include <tuple>
#include <utility>

namespace game {

std::optional<Hud> Hud::load(const std::filesystem::path& assetRoot) {
    std::array<engine::MeshData, 10> digitMeshesData;
    for (int i = 0; i < 10; ++i) {
        std::optional<engine::MeshData> mesh =
            engine::loadObj(assetRoot / ("hud/digit_" + std::to_string(i) + ".obj"));
        if (!mesh) {
            return std::nullopt; // loadObj printed the reason
        }
        digitMeshesData[i] = std::move(*mesh);
    }

    std::array<engine::Mesh, 10> digitMeshes = std::apply(
        [](auto&&... meshData) {
            return std::array<engine::Mesh, 10>{
                engine::Mesh(std::forward<decltype(meshData)>(meshData))...};
        },
        std::move(digitMeshesData));

    const std::optional<engine::MeshData> mMeshData =
        engine::loadObj(assetRoot / "hud/digit_m.obj");
    if (!mMeshData) {
        return std::nullopt; // loadObj printed the reason
    }

    return Hud{std::move(digitMeshes), engine::Mesh(*mMeshData)};
}

void Hud::drawDistance(engine::Renderer& renderer, float meters) const {
    std::array<int, kMaxDigits> digits{};
    const int numDigits = digitsOf(meters, digits);

    std::array<math::Vec2, kMaxDigits + 1> origins{};
    const int numGlyphs = layout(
        renderer.hudWidth(), std::span(digits).first(static_cast<std::size_t>(numDigits)), origins);

    const math::Mat4 glyphScale = math::scale(math::Vec3(kGlyphHeight, kGlyphHeight, 1.0F));
    for (int i = 0; i < numGlyphs; ++i) {
        const engine::Mesh& mesh =
            i == 0
                ? mMesh_
                : digitMeshes_[static_cast<std::size_t>(digits[static_cast<std::size_t>(i - 1)])];
        const math::Vec2 at = origins[static_cast<std::size_t>(i)];
        renderer.submitHud(mesh, math::translate(math::Vec3(at.x, at.y, 0.0F)) * glyphScale);
    }
}

int Hud::layout(float canvasWidth, std::span<const int> digits,
                std::array<math::Vec2, kMaxDigits + 1>& origins) noexcept {
    // Top-right corner of the canvas, origin bottom-left: the 'm' sits at the anchor, every further
    // glyph one advance to the left.

    const int numGlyphs = static_cast<int>(digits.size()) + 1;
    const float top = engine::Renderer::kHudHeight - kMargin - kGlyphHeight;
    const float anchor = canvasWidth - kMargin - (kGlyphCellWidth * kGlyphHeight);

    for (int i = 0; i < numGlyphs; ++i) {
        origins[static_cast<std::size_t>(i)] =
            math::Vec2(anchor - (static_cast<float>(i) * kAdvance), top);
    }
    return numGlyphs;
}

int Hud::digitsOf(float meters, std::array<int, kMaxDigits>& out) noexcept {
    constexpr double kLargest = 999'999'999.0; // kMaxDigits nines
    int value = static_cast<int>(std::clamp(static_cast<double>(meters), 0.0, kLargest));
    int count = 0;
    do {
        out[static_cast<std::size_t>(count)] = value % 10;
        value /= 10;
        ++count;
    } while (value > 0 && count < kMaxDigits);
    return count;
}

Hud::Hud(std::array<engine::Mesh, 10> digitMeshes, engine::Mesh mMesh)
    : digitMeshes_(std::move(digitMeshes)), mMesh_(std::move(mMesh)) {}

} // namespace game
