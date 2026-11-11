#include "game/hud.hpp"

#include "engine/math/transform.hpp"
#include "engine/obj.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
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

    std::vector<engine::Mesh> letterMeshes;
    letterMeshes.reserve(kLetterCount);
    for (std::size_t i = 0; i < kLetterCount; ++i) {
        const char letter = static_cast<char>('a' + static_cast<char>(i));
        std::optional<engine::MeshData> mesh =
            engine::loadObj(assetRoot / (std::string("hud/letter_") + letter + ".obj"));
        if (!mesh) {
            return std::nullopt; // loadObj printed the reason
        }
        letterMeshes.emplace_back(std::move(*mesh));
    }

    return Hud{std::move(digitMeshes), engine::Mesh(*mMeshData), std::move(letterMeshes)};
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

void Hud::drawText(engine::Renderer& renderer, std::string_view text, math::Vec2 center,
                   float height) const {
    text = text.substr(0, kMaxTextLength);
    const math::Mat4 glyphScale = math::scale(math::Vec3(height, height, 1.0F));
    const float left = center.x - (0.5F * textWidth(text.size(), height));
    const float bottom = center.y - (0.5F * height);
    for (std::size_t i = 0; i < text.size(); ++i) {
        const engine::Mesh* mesh = glyphMesh(text[i]);
        if (mesh == nullptr) {
            continue; // a gap one advance wide
        }
        const float x = left + (static_cast<float>(i) * kAdvanceShare * height);
        renderer.submitHud(*mesh, math::translate(math::Vec3(x, bottom, 0.0F)) * glyphScale);
    }
}

float Hud::textWidth(std::size_t length, float height) noexcept {
    if (length == 0) {
        return 0.0F;
    }
    // Every glyph but the last takes a whole advance; the last only its cell.
    return ((static_cast<float>(length - 1) * kAdvanceShare) + kGlyphCellWidth) * height;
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

Hud::Hud(std::vector<engine::Mesh> digitMeshes, engine::Mesh mMesh,
         std::vector<engine::Mesh> letterMeshes)
    : digitMeshes_{std::move(digitMeshes)}, mMesh_{std::move(mMesh)},
      letterMeshes_{std::move(letterMeshes)} {}

const engine::Mesh* Hud::glyphMesh(char glyph) const noexcept {
    if (glyph >= '0' && glyph <= '9') {
        return &digitMeshes_[static_cast<std::size_t>(glyph - '0')];
    }
    if (glyph >= 'A' && glyph <= 'Z') {
        return &letterMeshes_[static_cast<std::size_t>(glyph - 'A')];
    }
    return nullptr;
}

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
