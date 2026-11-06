#include "game/hud.hpp"

#include "engine/math/transform.hpp"
#include "engine/obj.hpp"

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
    const int numDigits = digitsOf(static_cast<int>(std::clamp(static_cast<double>(meters), 0.0,
                                                               static_cast<double>(kMaxValue))),
                                   digits);

    drawGlyphs(renderer, std::span(digits).first(static_cast<std::size_t>(numDigits)), 0, true);
}

void Hud::drawScore(engine::Renderer& renderer, int score) const {
    std::array<int, kMaxDigits> digits{};
    const int numDigits = digitsOf(score, digits);

    drawGlyphs(renderer, std::span(digits).first(static_cast<std::size_t>(numDigits)), 1, false);
}

int Hud::layout(float canvasWidth, std::span<const int> digits,
                std::array<math::Vec2, kMaxDigits + 1>& origins, int row, bool withUnit) noexcept {
    // Top-right corner of the canvas, origin bottom-left: the 'm' sits at the anchor, every further
    // glyph one advance to the left.

    const int numGlyphs = static_cast<int>(digits.size()) + (withUnit ? 1 : 0);
    const float top = engine::Renderer::kHudHeight - kMargin - kGlyphHeight -
                      (static_cast<float>(row) * (kGlyphHeight + kRowGap));
    const float anchor = canvasWidth - kMargin - (kGlyphCellWidth * kGlyphHeight);

    for (int i = 0; i < numGlyphs; ++i) {
        origins[static_cast<std::size_t>(i)] =
            math::Vec2(anchor - (static_cast<float>(i) * kAdvance), top);
    }
    return numGlyphs;
}

int Hud::digitsOf(int value, std::array<int, kMaxDigits>& out) noexcept {
    value = std::clamp(value, 0, kMaxValue);

    int count = 0;
    do {
        out[static_cast<std::size_t>(count)] = value % 10;
        value /= 10;
        ++count;
    } while (value > 0 && count < kMaxDigits);
    return count;
}

Hud::Hud(std::array<engine::Mesh, 10> digitMeshes, engine::Mesh mMesh)
    : digitMeshes_{std::move(digitMeshes)}, mMesh_{std::move(mMesh)} {}

void Hud::drawGlyphs(engine::Renderer& renderer, std::span<const int> digits, int row,
                     bool withUnit) const noexcept {
    const math::Mat4 glyphScale = math::scale(math::Vec3(kGlyphHeight, kGlyphHeight, 1.0F));
    std::array<math::Vec2, kMaxDigits + 1> origins{};
    const int numGlyphs = layout(renderer.hudWidth(), digits, origins, row, withUnit);
    const std::size_t unit = withUnit ? 1 : 0;
    for (int i = 0; i < numGlyphs; ++i) {
        const engine::Mesh& mesh = (withUnit && i == 0)
                                       ? mMesh_
                                       : digitMeshes_[static_cast<std::size_t>(
                                             digits[static_cast<std::size_t>(i) - unit])];
        const math::Vec2 at = origins[static_cast<std::size_t>(i)];
        renderer.submitHud(mesh, math::translate(math::Vec3(at.x, at.y, 0.0F)) * glyphScale);
    }
}

} // namespace game
