#include "engine/texture/bmp.hpp"

#include "engine/io/io.hpp"

#include <cstring>
#include <iostream>

namespace engine {

std::array<std::uint8_t, 3> Image::pixel(int x, int yFromBottom) const {
    if (x < 0 || x >= width || yFromBottom < 0 || yFromBottom >= height) {
        return {0, 0, 0};
    }
    const std::size_t index =
        (static_cast<std::size_t>(yFromBottom) * static_cast<std::size_t>(width)) +
        static_cast<std::size_t>(x);
    const std::size_t rgbIndex = index * 3;
    return {rgb[rgbIndex], rgb[rgbIndex + 1], rgb[rgbIndex + 2]};
}

namespace {

constexpr std::size_t kHeaderSize = 54; // 14 bytes file header + 40 bytes BITMAPINFOHEADER

// assume little-endian host architecture for reading BMP headers
std::uint16_t readU16(std::span<const std::uint8_t> bytes, std::size_t offset) {
    std::uint16_t value{};
    std::memcpy(&value, bytes.data() + offset, sizeof(value));
    return value;
}

std::uint32_t readU32(std::span<const std::uint8_t> bytes, std::size_t offset) {
    std::uint32_t value{};
    std::memcpy(&value, bytes.data() + offset, sizeof(value));
    return value;
}

std::int32_t readI32(std::span<const std::uint8_t> bytes, std::size_t offset) {
    std::int32_t value{};
    std::memcpy(&value, bytes.data() + offset, sizeof(value));
    return value;
}

std::optional<Image> fail(std::string_view name, std::string_view reason) {
    std::cerr << "Failed to parse BMP file: " << name << ", reason: " << reason << "\n";
    return std::nullopt;
}

} // namespace

std::optional<Image> parseBmp(std::span<const std::uint8_t> bytes, std::string_view name) {
    if (bytes.size() < kHeaderSize) {
        return fail(name, "file too small");
    }

    if (bytes[0] != 'B' || bytes[1] != 'M') {
        return fail(name, "invalid BMP signature");
    }

    const std::uint32_t pixelDataOffset = readU32(bytes, 10);
    if (pixelDataOffset >= bytes.size()) {
        return fail(name, "pixel data offset out of bounds");
    }

    const std::uint32_t compression = readU32(bytes, 30);
    if (compression != 0) {
        return fail(name, "unsupported compression (only uncompressed BMP supported)");
    }

    const std::uint32_t planes = readU16(bytes, 26);
    if (planes != 1) {
        return fail(name, "invalid number of planes (must be 1)");
    }

    const std::int32_t width = readI32(bytes, 18);
    const std::int32_t height = readI32(bytes, 22);
    if (height <= 0) {
        return fail(name, "top-down BMP images are not supported");
    }
    if (width <= 0) {
        return fail(name, "invalid image dimensions");
    }

    const std::uint16_t bitsPerPixel = readU16(bytes, 28);
    if (bitsPerPixel != 24) {
        return fail(name, "unsupported bits per pixel (only 24-bit supported)");
    }

    const std::size_t rowSize = (((static_cast<std::size_t>(width) * 3) + 3) / 4) * 4;
    const std::size_t pixelDataSize = rowSize * static_cast<std::size_t>(height);
    if (pixelDataOffset + pixelDataSize > bytes.size()) {
        return fail(name, "pixel data out of bounds");
    }

    Image image;
    image.width = width;
    image.height = height;
    image.rgb.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 3);

    for (std::int32_t y = 0; y < height; ++y) {
        const std::size_t srcRowStart = pixelDataOffset + (static_cast<std::size_t>(y) * rowSize);
        const std::size_t dstRowStart =
            static_cast<std::size_t>(y) * static_cast<std::size_t>(width) * 3;

        for (std::int32_t x = 0; x < width; ++x) {
            const std::size_t srcIndex = srcRowStart + (static_cast<std::size_t>(x) * 3);
            const std::size_t dstIndex = dstRowStart + (static_cast<std::size_t>(x) * 3);
            // BMP stores pixels in BGR order, converting to RGB
            image.rgb[dstIndex] = bytes[srcIndex + 2];
            image.rgb[dstIndex + 1] = bytes[srcIndex + 1];
            image.rgb[dstIndex + 2] = bytes[srcIndex];
        }
    }

    return image;
}

std::optional<Image> loadBmp(const std::filesystem::path& path) {
    const auto bytes = engine::readFile(path);
    if (!bytes) {
        std::cerr << "Failed to read BMP file: " << path.string() << "\n";
        return std::nullopt;
    }
    return parseBmp(*bytes, path.string());
}

} // namespace engine
