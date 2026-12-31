#include "ui/hd_film.h"

#include <algorithm>
#include <array>
#include <string>

#include "assets/hd_store.h"
#include "core/log.h"

namespace oa {

namespace {

// The screen's size.
constexpr std::uint32_t kWidth = 640;
constexpr std::uint32_t kHeight = 480;
// The largest picture file of a frame: far above any real one.
constexpr std::uint32_t kMaxPicture = 64U << 20;

std::uint32_t u32_at(const std::vector<std::uint8_t>& d, std::size_t at) {
  return std::uint32_t{d[at]} | std::uint32_t{d[at + 1]} << 8 | std::uint32_t{d[at + 2]} << 16 |
         std::uint32_t{d[at + 3]} << 24;
}

std::vector<std::uint8_t> read(std::ifstream& in, std::uint64_t at, std::size_t size) {
  std::vector<std::uint8_t> out(size);
  in.seekg(static_cast<std::streamoff>(at));
  in.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(size));
  if (!in) {
    in.clear();
    out.clear();
  }
  return out;
}

}  // namespace

std::unique_ptr<HdFilm> HdFilm::open(std::string_view file) {
  if (hd_store() == nullptr) {
    return nullptr;
  }
  std::string name = HdStore::key(file);
  name.resize(std::min(name.size(), name.rfind('_')));
  auto film = std::make_unique<HdFilm>();
  film->in_.open(hd_store()->folder() / "film" / (name + ".hdm"), std::ios::binary);
  if (!film->in_) {
    return nullptr;
  }
  const std::vector<std::uint8_t> head = read(film->in_, 0, 24);
  if (head.empty() || std::string_view(reinterpret_cast<const char*>(head.data()), 4) != "OAHM") {
    log_warning("HD pack: the film {} cannot be read", name);
    return nullptr;
  }
  const std::uint32_t count = u32_at(head, 4);
  const std::uint32_t x = u32_at(head, 8);
  const std::uint32_t y = u32_at(head, 12);
  const std::uint32_t width = u32_at(head, 16);
  const std::uint32_t height = u32_at(head, 20);
  // Within the screen.
  if (width == 0 || height == 0 || x > kWidth || width > kWidth - x || y > kHeight || height > kHeight - y) {
    log_warning("HD pack: the film {} has a bad picture box", name);
    return nullptr;
  }
  film->x_ = static_cast<int>(x);
  film->y_ = static_cast<int>(y);
  film->width_ = static_cast<int>(width);
  film->height_ = static_cast<int>(height);
  const std::vector<std::uint8_t> table =
      count > 100'000 ? std::vector<std::uint8_t>{} : read(film->in_, 24, std::size_t{12} * count);
  for (std::size_t i = 0; i + 12 <= table.size(); i += 12) {
    film->frames_.push_back(
        {std::uint64_t{u32_at(table, i)} | std::uint64_t{u32_at(table, i + 4)} << 32, u32_at(table, i + 8)});
  }
  return film->frames_.empty() ? nullptr : std::move(film);
}

void HdFilm::draw(HdCanvas& hd, int n) {
  if (n < 0 || static_cast<std::size_t>(n) >= frames_.size()) {
    return;
  }
  const Entry& e = frames_[static_cast<std::size_t>(n)];
  if (e.size > kMaxPicture) {
    log_warning("HD pack: bad picture of the film's frame {}", n);
    return;
  }
  int w = 0;
  int h = 0;
  const std::vector<std::uint32_t> px = decode_picture(read(in_, e.offset, e.size), w, h);
  const int left = x_ * kHdScale;
  const int top = y_ * kHdScale;
  if (px.empty() || w != width_ * kHdScale || h != height_ * kHdScale || w > hd.width() - left ||
      h > hd.height() - top) {
    log_warning("HD pack: bad picture of the film's frame {}", n);
    return;
  }
  for (int y = 0; y < h; ++y) {
    const std::uint32_t* s = px.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(w);
    std::transform(s, s + w, hd.row(top + y) + left, [](std::uint32_t v) { return v & 0xffffffU; });
  }
  hd.touch(x_, y_, x_ + width_ - 1, y_ + height_ - 1);
}

void HdFilm::draw_text(HdCanvas& hd, const Font& font, std::string_view text, int x, int y) {
  const int rows = font.height * kHdScale;
  const int top = y * kHdScale;
  if (y < 0 || rows > hd.height() - top) {
    return;
  }
  std::fill(hd.row(top), hd.row(top) + static_cast<std::ptrdiff_t>(rows) * hd.width(), 0U);
  hd.touch(0, y, hd.width() / kHdScale - 1, y + font.height - 1);
  // The letters' rows: their red, green and blue planes.
  if (!font.hd || font.hd->rows != 3 * rows) {
    return;
  }
  int left = x * kHdScale;
  for (const char ch : text) {
    const auto c = static_cast<std::size_t>(static_cast<unsigned char>(ch));
    if (c >= font.hd->glyphs.size()) {
      continue;
    }
    const std::vector<std::uint8_t>& g = font.hd->glyphs[c];
    const int w = font.widths[c] * kHdScale;
    const std::size_t plane = static_cast<std::size_t>(w) * static_cast<std::size_t>(rows);
    for (int j = 0; j < rows && left >= 0 && left + w <= hd.width(); ++j) {
      std::uint32_t* d = hd.row(top + j) + left;
      const std::uint8_t* s = g.data() + static_cast<std::size_t>(j) * static_cast<std::size_t>(w);
      for (int i = 0; i < w; ++i) {
        d[i] = (1U << 24) | std::uint32_t{s[i]} << 16 | std::uint32_t{s[static_cast<std::size_t>(i) + plane]} << 8 |
               s[static_cast<std::size_t>(i) + 2 * plane];
      }
    }
    left += w;
  }
}

}  // namespace oa
