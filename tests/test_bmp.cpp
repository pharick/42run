// M1.7: the BMP parser (engine::parseBmp / loadBmp) on hand-built files and on assets/palette.bmp;
// M3.7: the emissive light mask next to it; M4.12: its green channel, the swatch's opacity.
// engine::Texture is driven through a fake GL table (upload format, sampling parameters, binding).

#include "engine/data/bmp.hpp"
#include "engine/data/image.hpp"
#include "engine/gl/gl.hpp"
#include "engine/gpu/texture.hpp"
#include "platform/fs/fs.hpp"
#include "support/capture_stderr.hpp"

#include <catch2/catch_amalgamated.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <set>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using engine::Image;
using engine::Texture;
using Rgb = std::array<std::uint8_t, 3>;

namespace Catch {
template <>
struct StringMaker<Rgb> {
    static std::string convert(const Rgb& c) {
        std::ostringstream out;
        out << "(" << int{c[0]} << ", " << int{c[1]} << ", " << int{c[2]} << ")";
        return out.str();
    }
};
} // namespace Catch

namespace {

constexpr Rgb rgb(std::uint8_t r, std::uint8_t g, std::uint8_t b) {
    return {r, g, b};
}

bool contains(const std::string& haystack, std::string_view needle) {
    return haystack.find(needle) != std::string::npos;
}

// ------------------------------------------------------------------ a BMP writer for the tests
void putU16(std::vector<std::uint8_t>& out, std::size_t at, std::uint16_t v) {
    out[at] = static_cast<std::uint8_t>(v & 0xFFU);
    out[at + 1] = static_cast<std::uint8_t>((v >> 8U) & 0xFFU);
}
void putU32(std::vector<std::uint8_t>& out, std::size_t at, std::uint32_t v) {
    for (std::size_t i = 0; i < 4; ++i) {
        out[at + i] = static_cast<std::uint8_t>((v >> (8U * i)) & 0xFFU);
    }
}

struct BmpSpec {
    std::int32_t width{3};
    std::int32_t height{2};
    std::uint16_t bpp{24};
    std::uint32_t compression{0};
    std::uint16_t planes{1};
    std::uint32_t extraHeaderBytes{0}; // gap between the 54-byte header and the pixel data
    std::vector<Rgb> pixels;           // bottom row first, left to right, as RGB
};

// Writes exactly what png2bmp.py / Pillow write: 14-byte file header, 40-byte info header,
// bottom-up BGR rows padded to 4 bytes. The spec knobs let the error tests break one thing.
std::vector<std::uint8_t> makeBmp(const BmpSpec& spec) {
    const auto w = static_cast<std::size_t>(spec.width > 0 ? spec.width : -spec.width);
    const auto h = static_cast<std::size_t>(spec.height > 0 ? spec.height : -spec.height);
    const std::size_t stride = ((w * 3) + 3) & ~std::size_t{3};
    const std::size_t offset = 54 + spec.extraHeaderBytes;
    std::vector<std::uint8_t> out(offset + (stride * h), 0);

    // at(): GCC 12 at -O2 follows the path where `out` is empty and calls out[0] a null
    // dereference.
    out.at(0) = 'B';
    out.at(1) = 'M';
    putU32(out, 2, static_cast<std::uint32_t>(out.size()));
    putU32(out, 10, static_cast<std::uint32_t>(offset));
    putU32(out, 14, 40);
    putU32(out, 18, static_cast<std::uint32_t>(spec.width));
    putU32(out, 22, static_cast<std::uint32_t>(spec.height));
    putU16(out, 26, spec.planes);
    putU16(out, 28, spec.bpp);
    putU32(out, 30, spec.compression);
    putU32(out, 34, static_cast<std::uint32_t>(stride * h));

    for (std::size_t y = 0; y < h; ++y) {
        for (std::size_t x = 0; x < w; ++x) {
            const std::size_t i = (y * w) + x;
            const Rgb c = i < spec.pixels.size() ? spec.pixels[i] : rgb(0, 0, 0);
            const std::size_t at = offset + (y * stride) + (x * 3);
            out[at] = c[2]; // B
            out[at + 1] = c[1];
            out[at + 2] = c[0]; // R
        }
        // Padding bytes get a recognisable value; they must never reach the image.
        for (std::size_t p = w * 3; p < stride; ++p) {
            out[offset + (y * stride) + p] = 0xEE;
        }
    }
    return out;
}

// 3x2: bottom row red, green, blue; top row white, grey, black. Stride 12 -> 3 pad bytes/row.
BmpSpec sampleSpec() {
    BmpSpec spec;
    spec.pixels = {rgb(255, 0, 0),     rgb(0, 255, 0),     rgb(0, 0, 255),
                   rgb(255, 255, 255), rgb(128, 128, 128), rgb(0, 0, 0)};
    return spec;
}

Image parsed(const std::vector<std::uint8_t>& bytes, std::string_view name = "inline.bmp") {
    auto image = engine::parseBmp(bytes, name);
    REQUIRE(image.has_value());
    if (!image.has_value()) {
        std::abort();
    }
    return *image;
}

// ------------------------------------------------------------------ fake GL for Texture
struct FakeGl {
    GLuint nextId{1};
    std::set<GLuint> live;
    GLenum activeUnit{GL_TEXTURE0};
    std::map<GLenum, GLuint> boundPerUnit; // unit -> texture bound while that unit was active
    GLint unpackAlignment{4};              // GL default
    struct Upload {
        GLint internalFormat;
        GLsizei width;
        GLsizei height;
        GLenum format;
        GLenum type;
        GLint unpackAlignment;
        std::vector<std::uint8_t> bytes; // copied only for GL_RGB, where the size is known
    };
    std::vector<Upload> uploads;
    std::map<GLuint, std::map<GLenum, GLint>> params; // texture -> pname -> value
};

// NOLINTBEGIN(cppcoreguidelines-avoid-non-const-global-variables)
// NOLINTBEGIN(bugprone-throwing-static-initialization)
FakeGl g;
// NOLINTEND(bugprone-throwing-static-initialization)
// NOLINTEND(cppcoreguidelines-avoid-non-const-global-variables)

void APIENTRY fakeGenTextures(GLsizei n, GLuint* textures) {
    for (GLsizei i = 0; i < n; ++i) {
        textures[i] = g.nextId++;
        g.live.insert(textures[i]);
    }
}
void APIENTRY fakeDeleteTextures(GLsizei n, const GLuint* textures) {
    for (GLsizei i = 0; i < n; ++i) {
        g.live.erase(textures[i]);
    }
}
void APIENTRY fakeActiveTexture(GLenum unit) {
    g.activeUnit = unit;
}
void APIENTRY fakeBindTexture(GLenum target, GLuint texture) {
    REQUIRE(target == GL_TEXTURE_2D);
    g.boundPerUnit[g.activeUnit] = texture;
}
void APIENTRY fakePixelStorei(GLenum pname, GLint param) {
    if (pname == GL_UNPACK_ALIGNMENT) {
        g.unpackAlignment = param;
    }
}
void APIENTRY fakeTexImage2D(GLenum target, GLint level, GLint internalFormat, GLsizei width,
                             GLsizei height, GLint border, GLenum format, GLenum type,
                             const void* data) {
    REQUIRE(target == GL_TEXTURE_2D);
    REQUIRE(level == 0);
    REQUIRE(border == 0);
    FakeGl::Upload up{.internalFormat = internalFormat,
                      .width = width,
                      .height = height,
                      .format = format,
                      .type = type,
                      .unpackAlignment = g.unpackAlignment,
                      .bytes = {}};
    if (format == GL_RGB && type == GL_UNSIGNED_BYTE && data != nullptr) {
        up.bytes.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 3);
        std::memcpy(up.bytes.data(), data, up.bytes.size());
    }
    g.uploads.push_back(std::move(up));
}
void APIENTRY fakeTexParameteri(GLenum target, GLenum pname, GLint param) {
    REQUIRE(target == GL_TEXTURE_2D);
    g.params[g.boundPerUnit[g.activeUnit]][pname] = param;
}
GLenum APIENTRY fakeGetError() {
    return GL_NO_ERROR;
}

void installFakeGl() {
    g = FakeGl{};
    gl::GenTextures = &fakeGenTextures;
    gl::DeleteTextures = &fakeDeleteTextures;
    gl::ActiveTexture = &fakeActiveTexture;
    gl::BindTexture = &fakeBindTexture;
    gl::PixelStorei = &fakePixelStorei;
    gl::TexImage2D = &fakeTexImage2D;
    gl::TexParameteri = &fakeTexParameteri;
    gl::GetError = &fakeGetError;
}

} // namespace

// ------------------------------------------------------------------ parser
TEST_CASE("parseBmp unpacks bottom-up BGR rows into tight RGB", "[engine][bmp]") {
    const Image img = parsed(makeBmp(sampleSpec()));
    CHECK(img.width == 3);
    CHECK(img.height == 2);
    CHECK(img.rgb.size() == std::size_t{3} * 2 * 3); // padding stripped

    // Row 0 is the bottom row, channels are R, G, B.
    CHECK(img.pixel(0, 0) == rgb(255, 0, 0));
    CHECK(img.pixel(1, 0) == rgb(0, 255, 0));
    CHECK(img.pixel(2, 0) == rgb(0, 0, 255));
    CHECK(img.pixel(0, 1) == rgb(255, 255, 255));
    CHECK(img.pixel(1, 1) == rgb(128, 128, 128));
    CHECK(img.pixel(2, 1) == rgb(0, 0, 0));

    // Raw layout: pixel (x, yFromBottom) at (y * width + x) * 3, R first.
    CHECK(img.rgb[0] == 255);
    CHECK(img.rgb[1] == 0);
    CHECK(img.rgb[2] == 0);
    CHECK(img.rgb[(3 * 3) + 0] == 255); // first pixel of the top row
    for (const std::uint8_t byte : img.rgb) {
        CHECK(byte != 0xEE); // no padding byte leaked through
    }
}

TEST_CASE("parseBmp honours the pixel data offset", "[engine][bmp]") {
    BmpSpec spec = sampleSpec();
    spec.extraHeaderBytes = 68; // e.g. a BITMAPV4HEADER follows the info header
    const Image img = parsed(makeBmp(spec), "v4.bmp");
    CHECK(img.pixel(0, 0) == rgb(255, 0, 0));
    CHECK(img.pixel(1, 1) == rgb(128, 128, 128));
}

TEST_CASE("parseBmp accepts a width whose rows need no padding", "[engine][bmp]") {
    BmpSpec spec;
    spec.width = 4;
    spec.height = 1;
    spec.pixels = {rgb(1, 2, 3), rgb(4, 5, 6), rgb(7, 8, 9), rgb(10, 11, 12)};
    const Image img = parsed(makeBmp(spec), "w4.bmp");
    CHECK(img.rgb.size() == 12);
    CHECK(img.pixel(3, 0) == rgb(10, 11, 12));
}

TEST_CASE("parseBmp rejects what the loader does not support, naming the file", "[engine][bmp]") {
    const CaptureStderr err;

    SECTION("not a BMP") {
        auto bytes = makeBmp(sampleSpec());
        bytes[0] = 'P';
        CHECK_FALSE(engine::parseBmp(bytes, "png.bmp").has_value());
        CHECK(contains(err.str(), "png.bmp"));
    }
    SECTION("truncated header") {
        const auto bytes = makeBmp(sampleSpec());
        const std::vector<std::uint8_t> head(bytes.begin(), bytes.begin() + 30);
        CHECK_FALSE(engine::parseBmp(head, "short.bmp").has_value());
        CHECK_FALSE(engine::parseBmp(std::span<const std::uint8_t>{}, "empty.bmp").has_value());
    }
    SECTION("truncated pixel data") {
        auto bytes = makeBmp(sampleSpec());
        bytes.resize(bytes.size() - 1);
        CHECK_FALSE(engine::parseBmp(bytes, "cut.bmp").has_value());
    }
    SECTION("pixel offset beyond the file") {
        auto bytes = makeBmp(sampleSpec());
        putU32(bytes, 10, 100000);
        CHECK_FALSE(engine::parseBmp(bytes, "offset.bmp").has_value());
    }
    SECTION("32 bits per pixel") {
        BmpSpec spec = sampleSpec();
        spec.bpp = 32;
        CHECK_FALSE(engine::parseBmp(makeBmp(spec), "bpp32.bmp").has_value());
    }
    SECTION("8 bits per pixel") {
        BmpSpec spec = sampleSpec();
        spec.bpp = 8;
        CHECK_FALSE(engine::parseBmp(makeBmp(spec), "bpp8.bmp").has_value());
    }
    SECTION("compressed") {
        BmpSpec spec = sampleSpec();
        spec.compression = 3; // BI_BITFIELDS
        CHECK_FALSE(engine::parseBmp(makeBmp(spec), "rle.bmp").has_value());
    }
    SECTION("top-down (negative height)") {
        BmpSpec spec = sampleSpec();
        spec.height = -2;
        CHECK_FALSE(engine::parseBmp(makeBmp(spec), "topdown.bmp").has_value());
    }
    SECTION("zero width") {
        BmpSpec spec = sampleSpec();
        spec.width = 0;
        CHECK_FALSE(engine::parseBmp(makeBmp(spec), "w0.bmp").has_value());
    }
    SECTION("planes != 1") {
        BmpSpec spec = sampleSpec();
        spec.planes = 2;
        CHECK_FALSE(engine::parseBmp(makeBmp(spec), "planes.bmp").has_value());
    }
}

// ------------------------------------------------------------------ the palette on disk
TEST_CASE("loadBmp reads assets/images/palette.bmp with the kit's swatch colors",
          "[engine][bmp][assets]") {
    const fs::path root = platform::fs::assetRoot();
    const auto palette = engine::loadBmp(root / "images" / "palette.bmp");
    REQUIRE(palette.has_value());
    const Image img = palette.value_or(Image{});

    CHECK(img.width == 128);
    CHECK(img.height == 96);
    CHECK(img.rgb.size() == std::size_t{128} * 96 * 3);

    // 8 x 6 swatches of 16 x 16 px; uv (0.8125, 0.91667) -> pixel (104, 88) etc. Colors from
    // tools/kit_core.py PALETTE. These two are what desk.obj's uvs point at (M1.7 done-when).
    CHECK(img.pixel(104, 88) == rgb(201, 173, 123)); // wood
    CHECK(img.pixel(40, 88) == rgb(31, 31, 33));     // charcoal
    CHECK(img.pixel(8, 88) == rgb(240, 240, 238));   // cream, row 0 col 0
    CHECK(img.pixel(8, 8) == rgb(22, 22, 26));       // cat, row 5 col 0 (bottom row)

    // Swatches are flat: the whole 16x16 block is one color (GL_NEAREST sampling relies on it).
    for (int dy = 0; dy < 16; ++dy) {
        for (int dx = 0; dx < 16; ++dx) {
            CHECK(img.pixel(96 + dx, 80 + dy) == rgb(201, 173, 123));
        }
    }

    const CaptureStderr err;
    CHECK_FALSE(engine::loadBmp(root / "images" / "nope.bmp").has_value());
    CHECK(contains(err.str(), "nope.bmp"));
}

TEST_CASE("assets/images/emissive_light_mask.bmp: red marks the unlit swatches, green is opacity",
          "[engine][bmp][assets]") {
    const fs::path root = platform::fs::assetRoot();
    const auto palette = engine::loadBmp(root / "images" / "palette.bmp");
    const auto mask = engine::loadBmp(root / "images" / "emissive_light_mask.bmp");
    REQUIRE(palette.has_value());
    REQUIRE(mask.has_value());
    const Image img = mask.value_or(Image{});
    const Image paletteImg = palette.value_or(Image{});

    // Same layout as the palette: the shader samples both at one uv.
    CHECK(img.width == paletteImg.width);
    CHECK(img.height == paletteImg.height);

    // EMISSIVE in tools/kit_core.py: screen_glow at column 1, row 1 and white at column 4, row 2
    // (rows from the top; BMP rows count from the bottom). OPACITY (M4.12): glass at column 2,
    // row 4, 0.3 of 255. Whole 16 x 16 blocks, like the swatches.
    const auto emissive = rgb(255, 255, 0); // unlit and opaque
    const auto lit = rgb(0, 255, 0);        // lit and opaque: every other swatch, and no swatch
    const auto glass = rgb(0, 76, 0);       // lit and blended
    for (int dy = 0; dy < 16; ++dy) {
        for (int dx = 0; dx < 16; ++dx) {
            CHECK(img.pixel(16 + dx, 64 + dy) == emissive); // screen_glow
            CHECK(img.pixel(64 + dx, 48 + dy) == emissive); // white
            CHECK(img.pixel(32 + dx, 16 + dy) == glass);    // glass
        }
    }
    CHECK(img.pixel(104, 88) == lit); // wood
    CHECK(img.pixel(40, 88) == lit);  // charcoal
    CHECK(img.pixel(8, 8) == lit);    // cat

    // Nothing else: those three values only, each on exactly its swatches. A cell with no swatch
    // is opaque too, so a stray uv never punches a hole.
    int emissives = 0;
    int glasses = 0;
    bool onlyKnownValues = true;
    for (int y = 0; y < img.height; ++y) {
        for (int x = 0; x < img.width; ++x) {
            const auto p = img.pixel(x, y);
            emissives += p == emissive ? 1 : 0;
            glasses += p == glass ? 1 : 0;
            onlyKnownValues = onlyKnownValues && (p == emissive || p == lit || p == glass);
        }
    }
    CHECK(onlyKnownValues);
    CHECK(emissives == 2 * 16 * 16);
    CHECK(glasses == 16 * 16);
}

// ------------------------------------------------------------------ Texture through the fake GL
TEST_CASE("Texture uploads tight RGB8 with nearest sampling and no mipmaps", "[engine][texture]") {
    installFakeGl();
    const Image img = parsed(makeBmp(sampleSpec()));

    {
        const Texture tex(img);
        REQUIRE(tex.id() != 0);
        CHECK(tex.width() == 3);
        CHECK(tex.height() == 2);
        CHECK(g.live == std::set<GLuint>{tex.id()});

        REQUIRE(g.uploads.size() == 1);
        const FakeGl::Upload& up = g.uploads[0];
        CHECK(up.internalFormat == GL_RGB8);
        CHECK(up.format == GL_RGB);
        CHECK(up.type == GL_UNSIGNED_BYTE);
        CHECK(up.width == 3);
        CHECK(up.height == 2);
        CHECK(up.unpackAlignment == 1); // rows are width * 3 bytes, not padded to 4
        CHECK(up.bytes == img.rgb);     // the parser's buffer goes up as is: bottom row first

        // Both filters nearest (no mipmaps exist, and swatches must not blend), clamp both axes.
        const auto& p = g.params[tex.id()];
        REQUIRE(p.contains(GL_TEXTURE_MIN_FILTER));
        REQUIRE(p.contains(GL_TEXTURE_MAG_FILTER));
        CHECK(p.at(GL_TEXTURE_MIN_FILTER) == GL_NEAREST);
        CHECK(p.at(GL_TEXTURE_MAG_FILTER) == GL_NEAREST);
        CHECK(p.at(GL_TEXTURE_WRAP_S) == GL_CLAMP_TO_EDGE);
        CHECK(p.at(GL_TEXTURE_WRAP_T) == GL_CLAMP_TO_EDGE);

        // bind(unit) selects GL_TEXTURE0 + unit, the same number the sampler uniform is set to.
        tex.bind(2);
        CHECK(g.activeUnit == GL_TEXTURE2);
        CHECK(g.boundPerUnit[GL_TEXTURE2] == tex.id());
        tex.bind(0);
        CHECK(g.activeUnit == GL_TEXTURE0);
        CHECK(g.boundPerUnit[GL_TEXTURE0] == tex.id());
    }
    CHECK(g.live.empty()); // destructor deleted it
}

TEST_CASE("Texture owns its GL object across moves", "[engine][texture]") {
    installFakeGl();
    const Image img = parsed(makeBmp(sampleSpec()));

    Texture a(img);
    const GLuint idA = a.id();
    Texture b(std::move(a));
    CHECK(b.id() == idA);
    CHECK(a.id() == 0); // NOLINT(bugprone-use-after-move): the moved-from state is the point
    CHECK(g.live == std::set<GLuint>{idA});

    Texture c(img);
    const GLuint idC = c.id();
    CHECK(g.live == std::set<GLuint>{idA, idC});
    c = std::move(b); // c's own texture goes, c now owns idA
    CHECK(c.id() == idA);
    CHECK(c.width() == 3);
    CHECK(g.live == std::set<GLuint>{idA});
}
