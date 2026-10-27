#pragma once

#include "engine/mesh.hpp"
#include "engine/renderer.hpp"

#include <array>
#include <filesystem>
#include <optional>

namespace game {

class Hud {
public:
    static constexpr float kGlyphHeight{6.0F}; // canvas units (6 % of the window height)
    static constexpr float kAdvance{0.8F * kGlyphHeight};
    static constexpr float kMargin{3.0F}; // from top and right edges of the window
    static constexpr int kMaxDigits{9};
    static constexpr float kGlyphCellWidth{0.6F};

    [[nodiscard]] static std::optional<Hud> load(const std::filesystem::path& assetRoot);

    Hud(const Hud&) = delete;
    Hud(Hud&&) noexcept = default;

    Hud& operator=(const Hud&) = delete;
    Hud& operator=(Hud&&) noexcept = default;

    ~Hud() = default;

    // "<meters> m", right-aligned in the top-right corner. Negative values clamp to 0,
    // more than kMaxDigits digits clamp to all nines. Never allocates.
    void drawDistance(engine::Renderer& renderer, float meters) const;

    // The glyph origins drawDistance would use, for tests: index 0 is the 'm', then the units
    // digit, tens, ... Returns the number of glyphs (digits + 1).
    [[nodiscard]] static int layout(float canvasWidth, std::span<const int> digits,
                                    std::array<math::Vec2, kMaxDigits + 1>& origins) noexcept;

    // Writes the decimal digits of meters, units first, into `out`; returns how many (>= 1).
    // Negative clamps to 0, more than kMaxDigits digits clamps to all nines.
    [[nodiscard]] static int digitsOf(float meters, std::array<int, kMaxDigits>& out) noexcept;

private:
    explicit Hud(std::array<engine::Mesh, 10> digitMeshes, engine::Mesh mMesh);

    std::array<engine::Mesh, 10> digitMeshes_;
    engine::Mesh mMesh_;
};

} // namespace game
