// M4.18a: the picture atlas of the interface, assets/images/portraits.bmp, as
// tools/portraits.py packs it from the eight paintings in docs/portraits/: four by two cells of
// 256 pixels, the faces in alphabetical order, row by row from the top-left, no gutter. Each
// painting sits on a flat background, so the corners of a cell tell which face it holds and
// where the grid lines are. And game::faceCell, which turns a Face into its cell of that atlas.

#include "engine/data/bmp.hpp"
#include "engine/data/image.hpp"
#include "engine/math/vec.hpp"
#include "game/view/portraits.hpp"
#include "platform/fs/fs.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string_view>

namespace {

using Rgb = std::array<std::uint8_t, 3>;

constexpr int kCell = 256;
constexpr int kColumns = 4;
constexpr int kRows = 2;

// The flat backgrounds of the paintings.
constexpr Rgb kTeal{23, 162, 172};
constexpr Rgb kGray{107, 116, 128};
constexpr Rgb kOrange{240, 138, 46};
constexpr Rgb kYellow{242, 201, 76};
constexpr Rgb kBlue{93, 127, 214};

struct Cell {
    std::string_view face;
    Rgb background;
};

// Alphabetical, row by row from the top-left: the order of game::Face.
constexpr std::array<Cell, 8> kCells{{
    {.face = "focus", .background = kTeal},
    {.face = "grin", .background = kTeal},
    {.face = "ouch", .background = kGray},
    {.face = "panic", .background = kOrange},
    {.face = "smug", .background = kTeal},
    {.face = "teary", .background = kGray},
    {.face = "wow", .background = kYellow},
    {.face = "yikes", .background = kBlue},
}};

// Scaling a flat color can move a channel by one step; no two backgrounds are that close.
bool sameColor(Rgb a, Rgb b) {
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (std::abs(static_cast<int>(a[i]) - static_cast<int>(b[i])) > 2) {
            return false;
        }
    }
    return true;
}

// The pixel `x` from the left and `yFromTop` from the top, as a painter counts.
Rgb at(const engine::Image& image, int x, int yFromTop) {
    return image.pixel(x, image.height - 1 - yFromTop);
}

} // namespace

TEST_CASE("The portrait atlas: four by two cells of 256, the faces in alphabetical order",
          "[assets][portraits]") {
    const std::optional<engine::Image> loaded = engine::loadBmp(
        std::filesystem::path(platform::fs::assetRoot()) / "images" / "portraits.bmp");
    REQUIRE(loaded.has_value());
    const engine::Image image = loaded.value_or(engine::Image{});
    REQUIRE(image.width == kColumns * kCell);
    REQUIRE(image.height == kRows * kCell);

    SECTION("every cell holds its face: the four corners are that painting's background") {
        for (std::size_t i = 0; i < kCells.size(); ++i) {
            const int left = static_cast<int>(i % kColumns) * kCell;
            const int top = static_cast<int>(i / kColumns) * kCell;
            INFO(kCells[i].face);
            CHECK(sameColor(at(image, left + 2, top + 2), kCells[i].background));
            CHECK(sameColor(at(image, left + kCell - 3, top + 2), kCells[i].background));
            CHECK(sameColor(at(image, left + 2, top + kCell - 3), kCells[i].background));
            CHECK(sameColor(at(image, left + kCell - 3, top + kCell - 3), kCells[i].background));
        }
    }
    SECTION("no gutter and no bleed: the last texel of a cell and the first of the next differ") {
        // ouch | panic in the top row, at mid height of the gap above the hair.
        CHECK(sameColor(at(image, (3 * kCell) - 1, 4), kGray));
        CHECK(sameColor(at(image, 3 * kCell, 4), kOrange));
        // panic over yikes: the row line.
        CHECK(sameColor(at(image, (3 * kCell) + 4, kCell - 1), kOrange));
        CHECK(sameColor(at(image, (3 * kCell) + 4, kCell), kBlue));
    }
    SECTION("a face is in the middle of its cell, not only background") {
        for (std::size_t i = 0; i < kCells.size(); ++i) {
            const int centerX = (static_cast<int>(i % kColumns) * kCell) + (kCell / 2);
            const int centerY = (static_cast<int>(i / kColumns) * kCell) + (kCell / 2);
            INFO(kCells[i].face);
            CHECK_FALSE(sameColor(at(image, centerX, centerY), kCells[i].background));
        }
    }
}

TEST_CASE("faceCell: a face's cell of the atlas, half a texel in from every edge",
          "[game][portraits]") {
    using game::Face;
    using game::faceCell;

    SECTION("the grid is the tool's: four columns, two rows, 256 texels a cell") {
        STATIC_CHECK(game::kFaceCount == 8);
        STATIC_CHECK(game::kFaceColumns == kColumns);
        STATIC_CHECK(game::kFaceRows == kRows);
        STATIC_CHECK(game::kFaceCellPixels == kCell);
        STATIC_CHECK(static_cast<int>(Face::Focus) == 0);
        STATIC_CHECK(static_cast<int>(Face::Yikes) == 7);
    }
    SECTION("texture y counts from the bottom: the first four faces are the upper half") {
        STATIC_CHECK(faceCell(Face::Focus).y > 0.5F);
        STATIC_CHECK(faceCell(Face::Panic).y > 0.5F);
        STATIC_CHECK(faceCell(Face::Smug).y < 0.5F);
        STATIC_CHECK(faceCell(Face::Yikes).y < 0.5F);
        STATIC_CHECK(faceCell(Face::Focus).x == faceCell(Face::Smug).x); // one column
        STATIC_CHECK(faceCell(Face::Panic).x == faceCell(Face::Yikes).x);
    }
    SECTION("in texels: half a texel inside the cell on every side") {
        const auto width = static_cast<float>(kColumns * kCell);
        const auto height = static_cast<float>(kRows * kCell);
        for (int i = 0; i < game::kFaceCount; ++i) {
            const math::Vec4 cell = faceCell(static_cast<Face>(i));
            const int column = i % kColumns;
            const int rowFromBottom = kRows - 1 - (i / kColumns);
            const auto left = static_cast<float>(column * kCell);
            const auto bottom = static_cast<float>(rowFromBottom * kCell);
            INFO("face " << i);
            CHECK(cell.x * width == Catch::Approx(left + 0.5F).margin(1e-3));
            CHECK(cell.y * height == Catch::Approx(bottom + 0.5F).margin(1e-3));
            CHECK(cell.z * width == Catch::Approx(static_cast<float>(kCell) - 1.0F).margin(1e-3));
            CHECK(cell.w * height == Catch::Approx(static_cast<float>(kCell) - 1.0F).margin(1e-3));
        }
    }
    SECTION("the cell of a face holds that face: its corner texel is the painting's background") {
        const std::optional<engine::Image> loaded = engine::loadBmp(
            std::filesystem::path(platform::fs::assetRoot()) / "images" / "portraits.bmp");
        REQUIRE(loaded.has_value());
        const engine::Image image = loaded.value_or(engine::Image{});
        for (std::size_t i = 0; i < kCells.size(); ++i) {
            const math::Vec4 cell = faceCell(static_cast<Face>(i));
            // The texel the cell's bottom-left corner lies in, and the one its top-right does.
            const int x = static_cast<int>(cell.x * static_cast<float>(image.width));
            const int y = static_cast<int>(cell.y * static_cast<float>(image.height));
            const int endX = static_cast<int>((cell.x + cell.z) * static_cast<float>(image.width));
            const int endY = static_cast<int>((cell.y + cell.w) * static_cast<float>(image.height));
            INFO(kCells[i].face);
            CHECK(sameColor(image.pixel(x, y), kCells[i].background));
            CHECK(sameColor(image.pixel(endX, endY), kCells[i].background));
        }
    }
}
