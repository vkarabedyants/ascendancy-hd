#include "platform/screenshot.h"

#include <format>
#include <fstream>
#include <stdexcept>

namespace oa {

namespace {

constexpr std::uint32_t kFileHeaderSize = 14;
constexpr std::uint32_t kInfoHeaderSize = 40;
constexpr std::uint32_t kPaletteSize = 256 * 4;

void put16(std::vector<std::uint8_t>& out, std::uint16_t v) {
  out.push_back(static_cast<std::uint8_t>(v & 0xff));
  out.push_back(static_cast<std::uint8_t>(v >> 8));
}

void put32(std::vector<std::uint8_t>& out, std::uint32_t v) {
  for (int shift = 0; shift < 32; shift += 8) {
    out.push_back(static_cast<std::uint8_t>((v >> shift) & 0xff));
  }
}

}  // namespace

std::vector<std::uint8_t> encode_bmp(const Image8& image, const Palette& palette) {
  const auto width = static_cast<std::uint32_t>(image.width());
  const auto height = static_cast<std::uint32_t>(image.height());
  const std::uint32_t stride = (width + 3) & ~3u;
  const std::uint32_t data_offset = kFileHeaderSize + kInfoHeaderSize + kPaletteSize;
  const std::uint32_t file_size = data_offset + stride * height;

  std::vector<std::uint8_t> out;
  out.reserve(file_size);
  out.push_back('B');
  out.push_back('M');
  put32(out, file_size);
  put32(out, 0);  // reserved
  put32(out, data_offset);

  put32(out, kInfoHeaderSize);
  put32(out, width);
  put32(out, height);  // positive: bottom-up rows
  put16(out, 1);       // planes
  put16(out, 8);       // bits per pixel
  put32(out, 0);       // BI_RGB
  put32(out, stride * height);
  put32(out, 2835);  // 72 dpi
  put32(out, 2835);
  put32(out, 256);  // colours used
  put32(out, 0);    // important colours: all

  for (const Rgb& c : palette.colors) {
    out.push_back(c.b);
    out.push_back(c.g);
    out.push_back(c.r);
    out.push_back(0);
  }
  for (int y = image.height() - 1; y >= 0; --y) {
    const auto row = image.row(y);
    out.insert(out.end(), row.begin(), row.end());
    out.insert(out.end(), stride - width, 0);
  }
  return out;
}

void save_bmp(const std::filesystem::path& path, const Image8& image, const Palette& palette) {
  const std::vector<std::uint8_t> data = encode_bmp(image, palette);
  std::ofstream out(path, std::ios::binary);
  if (!out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()))) {
    throw std::runtime_error(std::format("cannot write {}", path.string()));
  }
}

void save_bmp24(const std::filesystem::path& path, const std::vector<std::uint32_t>& pixels, int width, int height) {
  const auto w = static_cast<std::uint32_t>(width);
  const auto h = static_cast<std::uint32_t>(height);
  const std::uint32_t stride = (w * 3 + 3) & ~3u;
  const std::uint32_t data_offset = kFileHeaderSize + kInfoHeaderSize;
  std::vector<std::uint8_t> out;
  out.reserve(data_offset + std::size_t{stride} * h);
  out.push_back('B');
  out.push_back('M');
  put32(out, data_offset + stride * h);
  put32(out, 0);
  put32(out, data_offset);
  put32(out, kInfoHeaderSize);
  put32(out, w);
  put32(out, h);
  put16(out, 1);
  put16(out, 24);
  for (const std::uint32_t v : {0U, stride * h, 2835U, 2835U, 0U, 0U}) {
    put32(out, v);
  }
  for (std::uint32_t y = h; y-- > 0;) {
    for (std::uint32_t x = 0; x < w; ++x) {
      const std::uint32_t c = pixels[std::size_t{y} * w + x];
      out.push_back(static_cast<std::uint8_t>(c & 0xff));
      out.push_back(static_cast<std::uint8_t>((c >> 8) & 0xff));
      out.push_back(static_cast<std::uint8_t>((c >> 16) & 0xff));
    }
    out.insert(out.end(), stride - w * 3, 0);
  }
  std::ofstream file(path, std::ios::binary);
  if (!file.write(reinterpret_cast<const char*>(out.data()), static_cast<std::streamsize>(out.size()))) {
    throw std::runtime_error(std::format("cannot write {}", path.string()));
  }
}

}  // namespace oa
