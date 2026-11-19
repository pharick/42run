#include "engine/data/bmp.hpp"

#include "engine/io/io.hpp"
#include "engine/io/parsing.hpp"

#include <cstddef>

namespace engine {

namespace {

constexpr std::size_t kHeaderSize{54}; // 14 bytes file header + 40 bytes BITMAPINFOHEADER
// Where each field starts, bytes from the start of the file.
constexpr std::size_t kPixelDataOffset{10};   // uint32, file header
constexpr std::size_t kWidthOffset{18};       // int32, BITMAPINFOHEADER from here on
constexpr std::size_t kHeightOffset{22};      // int32, positive: rows bottom-up
constexpr std::size_t kPlanesOffset{26};      // uint16, always 1
constexpr std::size_t kBitsOffset{28};        // uint16, bits per pixel
constexpr std::size_t kCompressionOffset{30}; // uint32, 0: none
constexpr std::uint16_t kBitsPerPixel{24};    // the one layout read
constexpr std::size_t kRowAlignment{4};       // bytes, a row is padded to it

} // namespace

std::optional<Image> parseBmp(std::span<const std::uint8_t> bytes, std::string_view name) {
    if (bytes.size() < kHeaderSize) {
        return fail(name, "file too small");
    }

    if (bytes[0] != 'B' || bytes[1] != 'M') {
        return fail(name, "invalid BMP signature");
    }

    const std::uint32_t pixelDataOffset = readU32(bytes, kPixelDataOffset);
    if (pixelDataOffset >= bytes.size()) {
        return fail(name, "pixel data offset out of bounds");
    }

    const std::uint32_t compression = readU32(bytes, kCompressionOffset);
    if (compression != 0) {
        return fail(name, "unsupported compression (only uncompressed BMP supported)");
    }

    const std::uint16_t planes = readU16(bytes, kPlanesOffset);
    if (planes != 1) {
        return fail(name, "invalid number of planes (must be 1)");
    }

    const std::int32_t width = readI32(bytes, kWidthOffset);
    const std::int32_t height = readI32(bytes, kHeightOffset);
    if (height <= 0) {
        return fail(name, "top-down BMP images are not supported");
    }
    if (width <= 0) {
        return fail(name, "invalid image dimensions");
    }

    const std::uint16_t bitsPerPixel = readU16(bytes, kBitsOffset);
    if (bitsPerPixel != kBitsPerPixel) {
        return fail(name, "unsupported bits per pixel (only 24-bit supported)");
    }

    const std::size_t rowBytes = static_cast<std::size_t>(width) * Image::kBytesPerPixel;
    const std::size_t rowSize = ((rowBytes + kRowAlignment - 1) / kRowAlignment) * kRowAlignment;
    const std::size_t pixelDataSize = rowSize * static_cast<std::size_t>(height);
    if (pixelDataOffset + pixelDataSize > bytes.size()) {
        return fail(name, "pixel data out of bounds");
    }

    Image image;
    image.width = width;
    image.height = height;
    image.rgb.resize(rowBytes * static_cast<std::size_t>(height));

    for (std::int32_t y = 0; y < height; ++y) {
        const std::size_t srcRowStart = pixelDataOffset + (static_cast<std::size_t>(y) * rowSize);
        const std::size_t dstRowStart = static_cast<std::size_t>(y) * rowBytes;

        for (std::int32_t x = 0; x < width; ++x) {
            const std::size_t srcIndex =
                srcRowStart + (static_cast<std::size_t>(x) * Image::kBytesPerPixel);
            const std::size_t dstIndex =
                dstRowStart + (static_cast<std::size_t>(x) * Image::kBytesPerPixel);
            // BMP stores pixels in BGR order, converting to RGB
            image.rgb[dstIndex] = bytes[srcIndex + 2];
            image.rgb[dstIndex + 1] = bytes[srcIndex + 1];
            image.rgb[dstIndex + 2] = bytes[srcIndex];
        }
    }

    return image;
}

std::optional<Image> loadBmp(const std::filesystem::path& path) {
    const std::optional<std::vector<std::uint8_t>> bytes = loadFile(path);
    if (!bytes) {
        return std::nullopt; // loadFile printed the reason
    }
    return parseBmp(*bytes, path.string());
}

} // namespace engine
