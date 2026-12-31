// Screenshots: an indexed frame saved as an 8-bit palettized `.bmp` file
// (copied from SilentHeritage).
#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

#include "core/image.h"

namespace oa {

// Returns `image` with `palette` encoded as an uncompressed 8-bit BMP
// (BITMAPINFOHEADER, 256 colours, bottom-up rows padded to 4 bytes).
std::vector<std::uint8_t> encode_bmp(const Image8& image, const Palette& palette);

// Writes `encode_bmp(image, palette)` to `path`; throws std::runtime_error if
// the file cannot be written.
void save_bmp(const std::filesystem::path& path, const Image8& image, const Palette& palette);

// Writes `width` x `height` pixels 0x..RRGGBB to `path` as a 24-bit BMP.
void save_bmp24(const std::filesystem::path& path, const std::vector<std::uint32_t>& pixels, int width, int height);

}  // namespace oa
