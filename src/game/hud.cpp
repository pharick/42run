#include "game/hud.hpp"

#include "engine/math/transform.hpp"
#include "engine/obj.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <string>
#include <utility>

namespace game {

std::optional<Hud> Hud::load(const std::filesystem::path& assetRoot) {
    std::vector<engine::Mesh> digitMeshes;
    digitMeshes.reserve(kDigitCount);
    for (std::size_t i = 0; i < kDigitCount; ++i) {
        std::optional<engine::MeshData> mesh =
            engine::loadObj(assetRoot / ("hud/digit_" + std::to_string(i) + ".obj"));
        if (!mesh) {
            return std::nullopt; // loadObj printed the reason
        }
        digitMeshes.emplace_back(std::move(*mesh));
    }

    const std::optional<engine::MeshData> mMeshData =
        engine::loadObj(assetRoot / "hud/digit_m.obj");
    if (!mMeshData) {
        return std::nullopt; // loadObj printed the reason
    }

    return Hud{std::move(digitMeshes), engine::Mesh(*mMeshData)};
}

void Hud::drawDistance(engine::Renderer& renderer, float meters) const {
    // Clamp as a float first: a value past INT_MAX must not reach the int conversion.
    const float whole = std::clamp(meters, 0.0F, static_cast<float>(kMaxValue));
    std::array<int, kMaxDigits> digits{};
    const std::size_t numDigits = digitsOf(static_cast<int>(whole), digits);

    drawGlyphs(renderer, std::span(digits).first(numDigits), 0, true);
}

void Hud::drawScore(engine::Renderer& renderer, int score) const {
    std::array<int, kMaxDigits> digits{};
    const std::size_t numDigits = digitsOf(score, digits);

    drawGlyphs(renderer, std::span(digits).first(numDigits), 1, false);
}

std::size_t Hud::layout(float canvasWidth, std::span<const int> digits,
                        std::array<math::Vec2, kMaxDigits + 1>& origins, int row,
                        bool withUnit) noexcept {
    // Top-right corner of the canvas, origin bottom-left: the 'm' sits at the anchor, every further
    // glyph one advance to the left.

    const std::size_t numGlyphs = digits.size() + (withUnit ? 1 : 0);
    const float top = engine::Renderer::kHudHeight - kMargin - kGlyphHeight -
                      (static_cast<float>(row) * (kGlyphHeight + kRowGap));
    const float anchor = canvasWidth - kMargin - (kGlyphCellWidth * kGlyphHeight);

    for (std::size_t i = 0; i < numGlyphs; ++i) {
        origins[i] = math::Vec2(anchor - (static_cast<float>(i) * kAdvance), top);
    }
    return numGlyphs;
}

std::size_t Hud::digitsOf(int value, std::array<int, kMaxDigits>& out) noexcept {
    value = std::clamp(value, 0, kMaxValue);

    std::size_t count = 0;
    do {
        out[count] = value % 10;
        value /= 10;
        ++count;
    } while (value > 0 && count < kMaxDigits);
    return count;
}

Hud::Hud(std::vector<engine::Mesh> digitMeshes, engine::Mesh mMesh)
    : digitMeshes_{std::move(digitMeshes)}, mMesh_{std::move(mMesh)} {}

void Hud::drawGlyphs(engine::Renderer& renderer, std::span<const int> digits, int row,
                     bool withUnit) const noexcept {
    const math::Mat4 glyphScale = math::scale(math::Vec3(kGlyphHeight, kGlyphHeight, 1.0F));
    std::array<math::Vec2, kMaxDigits + 1> origins{};
    const std::size_t numGlyphs = layout(renderer.hudWidth(), digits, origins, row, withUnit);
    const std::size_t unit = withUnit ? 1 : 0;
    for (std::size_t i = 0; i < numGlyphs; ++i) {
        // Glyph 0 is the 'm' when there is one; the digits follow, units first.
        const engine::Mesh& mesh = (withUnit && i == 0)
                                       ? mMesh_
                                       : digitMeshes_[static_cast<std::size_t>(digits[i - unit])];
        const math::Vec2 at = origins[i];
        renderer.submitHud(mesh, math::translate(math::Vec3(at.x, at.y, 0.0F)) * glyphScale);
    }
}

} // namespace game
