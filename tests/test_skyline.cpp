// M4.11b: the skyline mask, assets/images/skyline.bmp, as tools/skyline.py makes it from the
// picture in docs/skyline/. Three masks in one 24-bit file: red is everything built, green
// the near row of temples alone, blue the lit windows of the far row's towers. The strip is 90
// degrees of horizon by 15 up, repeats round with no seam, and is empty at its top. What the
// sky shader makes of it is the pass's own test.

#include "engine/data/bmp.hpp"
#include "engine/data/image.hpp"
#include "platform/fs/fs.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>

namespace {

// One pixel's three masks as plain ints: built, near row, windows.
struct Masks {
    int built{0};
    int nearRow{0};
    int lit{0};

    bool operator==(const Masks&) const = default;
};

constexpr int kWidth = 2048;
constexpr int kHeight = 341; // 2048 * 15 / 90: the same scale up as across
constexpr int kSolid = 128;  // a mask's value from which a pixel counts as covered

// The pixel `x` from the left and `up` rows above the ground line: the way the shader reads
// it, v from the bottom. A BMP stores its rows bottom-up, and so does engine::Image.
Masks at(const engine::Image& image, int x, int up) {
    const std::array<std::uint8_t, 3> rgb = image.pixel(x, up);
    return {.built = rgb[0], .nearRow = rgb[1], .lit = rgb[2]};
}

// What the masks cover, counted once.
struct Shares {
    double built{0.0};
    double nearRow{0.0};
    double lit{0.0};
    int greenOverRed{0};  // pixels where the near mask is above the built one
    int strayWindows{0};  // lit pixels not on a solid far wall
    int highestBuilt{-1}; // rows above the ground line
};

Shares measure(const engine::Image& image) {
    Shares out;
    for (int up = 0; up < image.height; ++up) {
        for (int x = 0; x < image.width; ++x) {
            const Masks p = at(image, x, up);
            out.built += p.built >= kSolid ? 1.0 : 0.0;
            out.nearRow += p.nearRow >= kSolid ? 1.0 : 0.0;
            out.lit += p.lit > 0 ? 1.0 : 0.0;
            out.greenOverRed += p.nearRow > p.built ? 1 : 0;
            out.strayWindows += (p.lit > 0 && (p.built != 255 || p.nearRow != 0)) ? 1 : 0;
            if (p.built >= kSolid) {
                out.highestBuilt = up;
            }
        }
    }
    const double pixels = static_cast<double>(image.width) * static_cast<double>(image.height);
    out.built /= pixels;
    out.nearRow /= pixels;
    out.lit /= pixels;
    return out;
}

// True when every pixel of the rows from `from` up to but not `to` has `mask` at `value`.
bool rowsAre(const engine::Image& image, int from, int to, int Masks::* mask, int value) {
    for (int up = from; up < to; ++up) {
        for (int x = 0; x < image.width; ++x) {
            if (at(image, x, up).*mask != value) {
                return false;
            }
        }
    }
    return true;
}

} // namespace

TEST_CASE("The skyline mask: 90 degrees of horizon by 15, three masks in three channels",
          "[assets][skyline]") {
    const std::optional<engine::Image> loaded = engine::loadBmp(
        std::filesystem::path(platform::fs::assetRoot()) / "images" / "skyline.bmp");
    REQUIRE(loaded.has_value());
    const engine::Image image = loaded.value_or(engine::Image{});
    REQUIRE(image.width == kWidth);
    REQUIRE(image.height == kHeight);
    const Shares shares = measure(image);

    SECTION("the same scale up as across: 2048 pixels for 90 degrees, 341 for 15") {
        STATIC_CHECK(kHeight == ((kWidth * 15) + 45) / 90); // rounded
    }
    SECTION("red is everything built, and green, the near row, is never above it") {
        CHECK(shares.greenOverRed == 0);
        CHECK(shares.built > shares.nearRow);
        // About a third of the strip is built and a sixth is the near row.
        CHECK(shares.built > 0.20);
        CHECK(shares.built < 0.45);
        CHECK(shares.nearRow > 0.08);
        CHECK(shares.nearRow < 0.25);
    }
    SECTION("the ground is solid in both rows, across the whole width") {
        CHECK(rowsAre(image, 0, 4, &Masks::built, 255));
        CHECK(rowsAre(image, 0, 4, &Masks::nearRow, 255));
    }
    SECTION("the top of the strip is empty: nothing is cut off where the shader stops") {
        const int top = kHeight - (kHeight / 16);
        CHECK(rowsAre(image, top, kHeight, &Masks::built, 0));
        CHECK(rowsAre(image, top, kHeight, &Masks::nearRow, 0));
        CHECK(rowsAre(image, top, kHeight, &Masks::lit, 0));
        // And the tallest tower comes close to it: the strip is not mostly air.
        CHECK(shares.highestBuilt > (kHeight * 8) / 10);
        CHECK(shares.highestBuilt < top);
    }
    SECTION("it repeats with no seam: the two ends are the same bare ground") {
        int differing = 0;
        int groundLeft = 0;
        int groundRight = 0;
        for (int up = 0; up < kHeight; ++up) {
            const Masks left = at(image, 0, up);
            const Masks right = at(image, kWidth - 1, up);
            differing += (left != right) ? 1 : 0;
            groundLeft += left.built >= kSolid ? 1 : 0;
            groundRight += right.built >= kSolid ? 1 : 0;
        }
        CHECK(differing == 0); // the tool eases the two ends to one profile
        CHECK(groundLeft == groundRight);
        CHECK(groundLeft < kHeight / 6); // low: no building is cut by the edge
        CHECK(at(image, 0, kHeight / 2).built == 0);
        CHECK(at(image, kWidth - 1, kHeight / 2).built == 0);
    }
    SECTION("the windows are on the far row's solid walls only, and they are few") {
        CHECK(shares.strayWindows == 0);
        CHECK(shares.lit > 0.002);
        CHECK(shares.lit < 0.03);
        // None in the haze at the ground.
        CHECK(rowsAre(image, 0, kHeight / 12, &Masks::lit, 0));
    }
    SECTION("the near row's tallest thing stands in the middle: Wat Arun, down the track") {
        int highest = -1;
        int where = 0;
        for (int up = 0; up < kHeight; ++up) {
            for (int x = 0; x < kWidth; ++x) {
                if (at(image, x, up).nearRow >= kSolid) {
                    highest = up;
                    where = x;
                }
            }
        }
        CHECK(highest > (kHeight * 6) / 10);
        CHECK(where > (kWidth * 4) / 10);
        CHECK(where < (kWidth * 6) / 10);
    }
}
