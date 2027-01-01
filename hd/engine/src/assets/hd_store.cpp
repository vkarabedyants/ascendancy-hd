#include "assets/hd_store.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <format>
#include <fstream>
#include <optional>
#include <span>

#include "assets/shp.h"
#include "core/log.h"
#include "core/parallel.h"

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#endif
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include "../third_party/stb/stb_image.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

namespace oa {

namespace {

constexpr std::uint32_t kFlagAlpha = 1;
constexpr std::uint32_t kFlagMatte = 2;
constexpr std::uint32_t kFlagLight = 4;
constexpr std::size_t kMemoryBudget = std::size_t{700} << 20;
constexpr int kBand = 64;

std::vector<std::uint8_t> read_all(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary | std::ios::ate);
  if (!in) {
    return {};
  }
  std::vector<std::uint8_t> data(static_cast<std::size_t>(in.tellg()));
  in.seekg(0);
  in.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size()));
  return data;
}

// A little-endian reader over a frame's bytes; reads past the end give 0.
struct Reader {
  std::span<const std::uint8_t> data;
  std::size_t pos = 0;

  std::uint32_t u32() {
    std::uint32_t v = 0;
    for (std::size_t k = 0; k < 4 && pos + k < data.size(); ++k) {
      v |= std::uint32_t{data[pos + k]} << (8 * k);
    }
    pos += 4;
    return v;
  }
  std::span<const std::uint8_t> chunk() {
    const std::size_t n = u32();
    if (pos > data.size() || n > data.size() - pos) {
      return {};
    }
    const auto out = data.subspan(pos, n);
    pos += n;
    return out;
  }
};

struct StbFree {
  void operator()(stbi_uc* p) const { stbi_image_free(p); }
};

// Scales RGBA `src` to `w` x `h`: the average of the covered pixels.
std::vector<std::uint8_t> resize_rgba(const stbi_uc* src, int sw, int sh, int w, int h) {
  std::vector<std::uint8_t> out(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4);
  for (int y = 0; y < h; ++y) {
    const int y0 = static_cast<int>(std::int64_t{y} * sh / h);
    const int y1 = std::max(y0 + 1, static_cast<int>(std::int64_t{y + 1} * sh / h));
    for (int x = 0; x < w; ++x) {
      const int x0 = static_cast<int>(std::int64_t{x} * sw / w);
      const int x1 = std::max(x0 + 1, static_cast<int>(std::int64_t{x + 1} * sw / w));
      std::array<unsigned, 4> sum{};
      for (int j = y0; j < y1; ++j) {
        for (int i = x0; i < x1; ++i) {
          const stbi_uc* p = src + (static_cast<std::size_t>(j) * static_cast<std::size_t>(sw) + static_cast<std::size_t>(i)) * 4;
          for (std::size_t k = 0; k < 3; ++k) {
            sum[k] += unsigned{p[k]} * p[3];
          }
          sum[3] += p[3];
        }
      }
      std::uint8_t* d = out.data() + (static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)) * 4;
      for (std::size_t k = 0; k < 3; ++k) {
        d[k] = static_cast<std::uint8_t>(sum[3] == 0 ? 0 : sum[k] / sum[3]);
      }
      d[3] = static_cast<std::uint8_t>(sum[3] / static_cast<unsigned>((x1 - x0) * (y1 - y0)));
    }
  }
  return out;
}

std::vector<std::uint8_t> inflate(std::span<const std::uint8_t> data, std::size_t size) {
  std::vector<std::uint8_t> out(size);
  const int n = stbi_zlib_decode_buffer(reinterpret_cast<char*>(out.data()), static_cast<int>(size),
                                        reinterpret_cast<const char*>(data.data()), static_cast<int>(data.size()));
  if (n != static_cast<int>(size)) {
    return {};
  }
  return out;
}

// The original's indices with the transparent pixels near a drawn one given
// that one's.
std::vector<std::uint8_t> spread(const std::vector<std::int16_t>& lo, int w, int h) {
  std::vector<std::int16_t> cur = lo;
  for (int pass = 0; pass < 2; ++pass) {
    std::vector<std::int16_t> next = cur;
    for (int y = 0; y < h; ++y) {
      for (int x = 0; x < w; ++x) {
        const auto at = [&](int i, int j) {
          return i < 0 || j < 0 || i >= w || j >= h ? std::int16_t{-1} : cur[static_cast<std::size_t>(j * w + i)];
        };
        std::int16_t& v = next[static_cast<std::size_t>(y * w + x)];
        for (const auto& [dx, dy] : {std::pair{-1, 0}, std::pair{1, 0}, std::pair{0, -1}, std::pair{0, 1}}) {
          if (v < 0) {
            v = at(x + dx, y + dy);
          }
        }
      }
    }
    cur = std::move(next);
  }
  std::vector<std::uint8_t> out(cur.size());
  std::ranges::transform(cur, out.begin(), [](std::int16_t v) { return static_cast<std::uint8_t>(std::max<int>(v, 0)); });
  return out;
}

int distance(std::uint32_t a, std::uint32_t b) {
  int d = 0;
  for (const int s : {0, 8, 16}) {
    const int k = static_cast<int>((a >> s) & 255U) - static_cast<int>((b >> s) & 255U);
    d += k * k;
  }
  return d;
}

std::uint32_t mix(std::uint32_t a, std::uint32_t b, std::uint32_t t) {
  const std::uint32_t rb = (((a & 0xff00ffU) * (256 - t) + (b & 0xff00ffU) * t) >> 8) & 0xff00ffU;
  const std::uint32_t g = (((a & 0xff00U) * (256 - t) + (b & 0xff00U) * t) >> 8) & 0xff00U;
  return rb | g;
}

// The palette entries of the race colours, which the colour tables of the
// races replace.
constexpr bool is_race(std::uint32_t index) { return index >= 0x10 && index <= 0x13; }

// The palette entry closest to colour `c` that is no race colour.
std::uint32_t closest_other(std::uint32_t c, const HdColors& colors) {
  std::uint32_t best = 0;
  int d = distance(c, colors[0]);
  for (std::uint32_t i = 1; i < colors.size() && d != 0; ++i) {
    if (const int e = distance(c, colors[i]); e < d && !is_race(i)) {
      d = e;
      best = i;
    }
  }
  return best;
}

// Makes `f` of a picture of light on black, `w` x `h`: a colour as bright as
// it can be, and as opaque as gives back the picture over black. The hot parts
// hide what is behind them, the glow only adds to it. `body`, when there is
// one, is the opacity of what shines: a dark part of it hides as well.
bool from_light(HdFrame& f, std::uint32_t w, std::uint32_t h, const std::vector<std::span<const std::uint8_t>>& strips,
                const std::vector<std::uint8_t>& body, const HdColors& colors) {
  const auto lo_w = static_cast<std::uint32_t>(f.width);
  const auto lo_h = static_cast<std::uint32_t>(f.height);
  if (w < lo_w || h < lo_h || w > 4096 || h > 4096 || ((w - lo_w) & 1U) != 0 || ((h - lo_h) & 1U) != 0) {
    return false;
  }
  // One index for all: the brightest of the frame's colours, so that the
  // fades of the palette take the glow along.
  std::uint32_t index = 0;
  std::uint32_t best = 0;
  for (const std::int16_t v : f.lo) {
    if (v >= 0) {
      const std::uint32_t c = colors[static_cast<std::size_t>(v)];
      if (const std::uint32_t sum = ((c >> 16) & 255U) + ((c >> 8) & 255U) + (c & 255U); sum > best && !is_race(static_cast<std::uint32_t>(v))) {
        best = sum;
        index = static_cast<std::uint32_t>(v);
      }
    }
  }
  const std::size_t total = std::size_t{w} * h;
  std::vector<std::uint32_t> pixels(total);
  std::vector<std::uint8_t> alpha(total);
  const std::size_t rows = (h + strips.size() - 1) / strips.size();
  std::atomic<bool> good = true;
  parallel_for(static_cast<int>(strips.size()), [&](int s) {
    const auto& data = strips[static_cast<std::size_t>(s)];
    const std::size_t begin = std::min(total, static_cast<std::size_t>(s) * rows * w);
    const std::size_t end = std::min(total, begin + rows * w);
    int pw = 0;
    int ph = 0;
    int comp = 0;
    const std::unique_ptr<stbi_uc, StbFree> px(
        stbi_load_from_memory(data.data(), static_cast<int>(data.size()), &pw, &ph, &comp, 3));
    if (!px || pw != static_cast<int>(w) || static_cast<std::size_t>(ph) * w != end - begin) {
      good = false;
      return;
    }
    const stbi_uc* p = px.get();
    for (std::size_t i = begin; i < end; ++i, p += 3) {
      const std::uint32_t top = std::max({p[0], p[1], p[2]});
      const std::uint32_t solid = body.empty() ? 0U : body[i];
      if (top < 3 && solid == 0) {  // the compression's noise
        pixels[i] = index << 24;
        alpha[i] = 0;
        continue;
      }
      const std::uint32_t a = std::max({std::min(255U, top + top / 4), solid, 1U});
      const auto full = [&](std::uint32_t c) { return std::min(255U, (c * 255U + a / 2) / a); };
      pixels[i] = (index << 24) | (full(p[0]) << 16) | (full(p[1]) << 8) | full(p[2]);
      alpha[i] = static_cast<std::uint8_t>(a);
    }
  });
  if (!good) {
    return false;
  }
  f.margin_x = static_cast<int>(w - lo_w) / 2;
  f.margin_y = static_cast<int>(h - lo_h) / 2;
  f.width = static_cast<int>(w);
  f.height = static_cast<int>(h);
  f.pixels = std::move(pixels);
  f.alpha = std::move(alpha);
  f.refined = true;
  return true;
}

std::optional<std::unique_ptr<HdStore>> g_store;

}  // namespace

std::vector<std::uint32_t> decode_picture(const std::vector<std::uint8_t>& data, int& width, int& height) {
  int comp = 0;
  const std::unique_ptr<stbi_uc, StbFree> px(
      stbi_load_from_memory(data.data(), static_cast<int>(data.size()), &width, &height, &comp, 4));
  if (!px) {
    return {};
  }
  std::vector<std::uint32_t> out(static_cast<std::size_t>(width) * static_cast<std::size_t>(height));
  for (std::size_t i = 0; i < out.size(); ++i) {
    const stbi_uc* p = px.get() + i * 4;
    out[i] = (std::uint32_t{p[0]} << 16) | (std::uint32_t{p[1]} << 8) | p[2];
  }
  return out;
}

std::size_t HdFrame::bytes() const {
  std::size_t n = (pixels.size() + base.size()) * 4 + alpha.size() + matte.size() + shade.size() + lo.size() * 2;
  for (const auto& m : mips) {
    n += m->bytes();
  }
  return n;
}

void HdFrame::refine(const HdColors& colors) {
  if (refined) {
    return;
  }
  refined = true;
  if (lo.empty() || margin_x != 0 || margin_y != 0) {
    return;
  }
  const auto fix = [&](std::vector<std::uint32_t>& px) {
    parallel_for((lo_height + 15) / 16, [&](int band) {
      for (int ly = band * 16; ly < std::min(lo_height, (band + 1) * 16); ++ly) {
        for (int lx = 0; lx < lo_width; ++lx) {
          // The distinct indices around.
          std::array<std::uint8_t, 9> near{};
          std::size_t n = 0;
          for (int j = std::max(0, ly - 1); j <= std::min(lo_height - 1, ly + 1); ++j) {
            for (int i = std::max(0, lx - 1); i <= std::min(lo_width - 1, lx + 1); ++i) {
              const std::int16_t v = lo[static_cast<std::size_t>(j * lo_width + i)];
              const auto c = static_cast<std::uint8_t>(v);
              if (v >= 0 && std::find(near.begin(), near.begin() + static_cast<std::ptrdiff_t>(n), c) ==
                                near.begin() + static_cast<std::ptrdiff_t>(n)) {
                near[n++] = c;
              }
            }
          }
          if (n < 2) {
            continue;
          }
          for (int y = ly * kHdScale; y < (ly + 1) * kHdScale; ++y) {
            for (int x = lx * kHdScale; x < (lx + 1) * kHdScale; ++x) {
              std::uint32_t& p = px[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)];
              std::uint8_t best = static_cast<std::uint8_t>(p >> 24);
              int d = distance(p, colors[best]);
              for (std::size_t k = 0; k < n; ++k) {
                if (const int e = distance(p, colors[near[k]]); e < d) {
                  d = e;
                  best = near[k];
                }
              }
              p = (p & 0xffffffU) | (std::uint32_t{best} << 24);
            }
          }
        }
      }
    });
  };
  fix(pixels);
  mips.clear();
}

const HdFrame& HdFrame::mip(int level) {
  if (level <= 0 || width < 2 || height < 2) {
    return *this;
  }
  while (static_cast<int>(mips.size()) < level) {
    const HdFrame& s = mips.empty() ? *this : *mips.back();
    if (s.width < 2 || s.height < 2) {
      break;
    }
    auto m = std::make_unique<HdFrame>();
    m->width = s.width / 2;
    m->height = s.height / 2;
    m->pixels.resize(static_cast<std::size_t>(m->width) * static_cast<std::size_t>(m->height));
    if (!s.alpha.empty()) {
      m->alpha.resize(m->pixels.size());
    }
    parallel_for((m->height + kBand - 1) / kBand, [&](int band) {
      for (int y = band * kBand; y < std::min(m->height, (band + 1) * kBand); ++y) {
        for (int x = 0; x < m->width; ++x) {
          std::array<std::uint32_t, 3> sum{};
          std::uint32_t weight = 0;
          std::uint32_t index = 0;
          std::uint32_t strongest = 0;
          for (int k = 0; k < 4; ++k) {
            const std::size_t at = static_cast<std::size_t>(y * 2 + (k >> 1)) * static_cast<std::size_t>(s.width) +
                                   static_cast<std::size_t>(x * 2 + (k & 1));
            const std::uint32_t a = s.alpha.empty() ? 255U : s.alpha[at];
            const std::uint32_t p = s.pixels[at];
            sum[0] += ((p >> 16) & 255U) * a;
            sum[1] += ((p >> 8) & 255U) * a;
            sum[2] += (p & 255U) * a;
            weight += a;
            if (k == 0 || a > strongest) {
              strongest = a;
              index = p & 0xff000000U;
            }
          }
          const std::size_t to = static_cast<std::size_t>(y) * static_cast<std::size_t>(m->width) + static_cast<std::size_t>(x);
          if (weight != 0) {
            m->pixels[to] = index | ((sum[0] / weight) << 16) | ((sum[1] / weight) << 8) | (sum[2] / weight);
          } else {
            m->pixels[to] = s.pixels[static_cast<std::size_t>(y * 2) * static_cast<std::size_t>(s.width) + static_cast<std::size_t>(x * 2)];
          }
          if (!m->alpha.empty()) {
            m->alpha[to] = static_cast<std::uint8_t>(weight / 4);
          }
        }
      }
    });
    mips.push_back(std::move(m));
  }
  return mips.empty() ? *this : *mips[std::min(mips.size(), static_cast<std::size_t>(level)) - 1];
}

HdArt::~HdArt() { store_.forget(*this); }

std::size_t HdArt::bytes() const {
  std::size_t n = 0;
  for (const auto& f : frames_) {
    n += f ? f->bytes() : 0;
  }
  return n;
}

std::shared_ptr<HdFrame> HdArt::frame(const Shape& shape, const HdColors& colors, int moment) {
  moment = std::clamp(moment, 0, store_.moments(file_) - 1);
  std::shared_ptr<HdFrame>& mine = frames_[static_cast<std::size_t>(moment)];
  if (mine) {
    const std::shared_ptr<HdFrame> out = mine;
    store_.used(*this, 0);
    return out;
  }
  const DecodedShape d = decode_shape(shape);
  std::vector<std::int16_t> lo(d.opaque.size());
  const auto px = d.pixels.pixels();
  for (std::size_t i = 0; i < lo.size(); ++i) {
    lo[i] = d.opaque[i] ? std::int16_t{px[i]} : std::int16_t{-1};
  }
  mine = store_.load(file_, index_, d.pixels.width(), d.pixels.height(), std::move(lo), colors, moment);
  const std::shared_ptr<HdFrame> out = mine;
  store_.used(*this, out->bytes());
  return out;
}

HdStore::HdStore(std::filesystem::path folder) : folder_(std::move(folder)) {
  std::error_code ec;
  for (const auto& e : std::filesystem::directory_iterator(folder_ / "frames", ec)) {
    if (e.path().extension() != ".hdp") {
      continue;
    }
    std::ifstream in(e.path(), std::ios::binary);
    std::array<std::uint8_t, 12> head{};
    in.read(reinterpret_cast<char*>(head.data()), static_cast<std::streamsize>(head.size()));
    Reader r{head, 4};
    const std::uint32_t version = r.u32();
    const std::uint32_t count = r.u32();
    if (!in || std::memcmp(head.data(), "OAHD", 4) != 0 || (version != 1 && version != 2) || count > 4096) {
      log_warning("HD pack: {} is not a frames file", e.path().filename().string());
      continue;
    }
    std::vector<std::uint8_t> table(std::size_t{count} * 12);
    in.read(reinterpret_cast<char*>(table.data()), static_cast<std::streamsize>(table.size()));
    Reader t{table};
    File file{std::vector<Entry>(count), version == 2 ? kHdMoments : 1};
    for (Entry& x : file.entries) {
      const std::uint64_t low = t.u32();
      x.offset = low | (std::uint64_t{t.u32()} << 32);
      x.size = t.u32();
    }
    files_.emplace(e.path().stem().string(), std::move(file));
  }
  log_info("HD pack {}: {} files", folder_.string(), files_.size());
}

bool HdStore::has(std::string_view file) const { return files_.find(file) != files_.end(); }

int HdStore::moments(std::string_view file) const {
  const auto it = files_.find(file);
  return it == files_.end() ? 1 : it->second.moments;
}

std::string HdStore::key(std::string_view file) {
  const std::size_t slash = file.find_last_of("\\/");
  std::string out(slash == std::string_view::npos ? file : file.substr(slash + 1));
  for (char& c : out) {
    c = c == '.' ? '_' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  return out;
}

std::shared_ptr<const HdFont> HdStore::font(std::string_view file, std::size_t count, int height,
                                            const std::vector<int>& widths) const {
  std::string name = key(file);
  name.resize(std::min(name.size(), name.rfind('_')));
  const std::vector<std::uint8_t> data = read_all(folder_ / "fonts" / (name + ".hdf"));
  if (data.empty()) {
    return nullptr;
  }
  Reader r{data};
  const std::uint32_t glyphs = r.u32();
  const std::uint32_t lines = r.u32();
  const std::uint32_t top = r.u32();
  const std::uint32_t rows = r.u32();
  // The file may have more glyphs than the font: a translation's are added
  // after the original's.
  bool same = glyphs >= count && glyphs <= 256 && lines == static_cast<std::uint32_t>(height) && rows <= 1024 &&
              data.size() >= 16 + glyphs;
  for (std::size_t i = 0; same && i < widths.size(); ++i) {
    same = data[16 + i] == widths[i];
  }
  if (!same) {
    log_warning("HD pack: the font {} is of another game font", name);
    return nullptr;
  }
  auto out = std::make_shared<HdFont>();
  out->top = static_cast<int>(top);
  out->rows = static_cast<int>(rows);
  std::size_t pos = 16 + glyphs;
  for (const int w : widths) {
    const std::size_t n = static_cast<std::size_t>(w * kHdScale) * rows;
    if (pos + n > data.size()) {
      log_warning("HD pack: the font {} is cut short", name);
      return nullptr;
    }
    out->glyphs.emplace_back(data.begin() + static_cast<std::ptrdiff_t>(pos),
                             data.begin() + static_cast<std::ptrdiff_t>(pos + n));
    pos += n;
  }
  return out;
}

std::shared_ptr<HdFrame> HdStore::load(const std::string& file, std::size_t index, int width, int height,
                                       std::vector<std::int16_t> lo, const HdColors& colors, int moment) {
  auto f = std::make_shared<HdFrame>();
  f->width = width * kHdScale;
  f->height = height * kHdScale;
  f->lo_width = width;
  f->lo_height = height;
  f->lo = std::move(lo);
  auto w = static_cast<std::size_t>(f->width);
  std::size_t total = w * static_cast<std::size_t>(f->height);
  f->pixels.resize(total);
  const std::vector<std::uint8_t> indices = spread(f->lo, width, height);
  const auto index_of = [&](int x, int y) {
    return std::uint32_t{indices[static_cast<std::size_t>(y / kHdScale * width + x / kHdScale)]} << 24;
  };

  // The player's own picture, of any size.
  const std::filesystem::path own = folder_ / "override" / file / std::format("{}.png", index);
  std::error_code ec;
  if (std::filesystem::exists(own, ec)) {
    const std::vector<std::uint8_t> data = read_all(own);
    int pw = 0;
    int ph = 0;
    int comp = 0;
    const std::unique_ptr<stbi_uc, StbFree> px(
        stbi_load_from_memory(data.data(), static_cast<int>(data.size()), &pw, &ph, &comp, 4));
    if (px) {
      const std::vector<std::uint8_t> rgba = resize_rgba(px.get(), pw, ph, f->width, f->height);
      f->alpha.resize(total);
      for (std::size_t i = 0; i < total; ++i) {
        const std::uint8_t* p = rgba.data() + i * 4;
        f->pixels[i] = index_of(static_cast<int>(i % w), static_cast<int>(i / w)) | (std::uint32_t{p[0]} << 16) |
                       (std::uint32_t{p[1]} << 8) | p[2];
        f->alpha[i] = p[3];
      }
      return f;
    }
    log_warning("HD pack: cannot read {}", own.string());
  }

  const auto from_pack = [&]() -> bool {
    const auto it = files_.find(file);
    if (it == files_.end()) {
      return false;
    }
    const std::vector<Entry>& entries = it->second.entries;
    const std::size_t place = index + entries.size() / static_cast<std::size_t>(it->second.moments) * static_cast<std::size_t>(moment);
    if (place >= entries.size() || entries[place].offset == 0) {
      return false;
    }
    const Entry& e = entries[place];
    std::vector<std::uint8_t> data(e.size);
    std::ifstream in(folder_ / "frames" / (file + ".hdp"), std::ios::binary);
    in.seekg(static_cast<std::streamoff>(e.offset));
    in.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size()));
    if (!in) {
      return false;
    }
    Reader r{data};
    const std::uint32_t fw = r.u32();
    const std::uint32_t fh = r.u32();
    const std::uint32_t flags = r.u32();
    const std::uint32_t strips = r.u32();
    if ((flags & kFlagLight) != 0) {
      if (strips == 0 || strips > 64) {
        return false;
      }
      std::vector<std::span<const std::uint8_t>> parts(strips);
      std::ranges::generate(parts, [&] { return r.chunk(); });
      std::vector<std::uint8_t> body;
      if ((flags & kFlagAlpha) != 0) {
        if (fw > 4096 || fh > 4096) {
          return false;
        }
        body = inflate(r.chunk(), std::size_t{fw} * fh);
        if (body.empty()) {
          return false;
        }
      }
      return from_light(*f, fw, fh, parts, body, colors);
    }
    if (fw != static_cast<std::uint32_t>(f->width) || fh != static_cast<std::uint32_t>(f->height) || strips == 0 ||
        strips > 64) {
      return false;
    }
    std::vector<std::span<const std::uint8_t>> chunks(strips);
    std::ranges::generate(chunks, [&] { return r.chunk(); });
    const int strip_rows = (f->height + static_cast<int>(strips) - 1) / static_cast<int>(strips);
    std::atomic<bool> good = true;
    parallel_for(static_cast<int>(strips), [&](int s) {
      int sw = 0;
      int sh = 0;
      int comp = 0;
      const auto& c = chunks[static_cast<std::size_t>(s)];
      const std::unique_ptr<stbi_uc, StbFree> px(
          stbi_load_from_memory(c.data(), static_cast<int>(c.size()), &sw, &sh, &comp, 3));
      const int y0 = s * strip_rows;
      if (!px || sw != f->width || sh != std::min(strip_rows, f->height - y0)) {
        good = false;
        return;
      }
      const stbi_uc* p = px.get();
      for (int y = y0; y < y0 + sh; ++y) {
        std::uint32_t* d = f->pixels.data() + static_cast<std::size_t>(y) * w;
        for (int x = 0; x < sw; ++x, p += 3) {
          d[x] = index_of(x, y) | (std::uint32_t{p[0]} << 16) | (std::uint32_t{p[1]} << 8) | p[2];
        }
      }
    });
    if (!good) {
      return false;
    }
    if ((flags & kFlagAlpha) != 0) {
      f->alpha = inflate(r.chunk(), total);
      if (f->alpha.empty()) {
        return false;
      }
    }
    if ((flags & kFlagMatte) != 0) {
      f->matte = inflate(r.chunk(), total);
      f->shade = inflate(r.chunk(), total);
      if (f->matte.empty() || f->shade.empty()) {
        return false;
      }
      f->base = f->pixels;
      for (std::size_t i = 0; i < total; ++i) {
        // What lies beside the race's part has no race colour, though the
        // original's pixel does: a colour table must not move it.
        if (f->matte[i] != 255 && is_race(f->base[i] >> 24)) {
          f->base[i] = (f->base[i] & 0xffffffU) | (closest_other(f->base[i], colors) << 24);
        }
        if (const std::uint32_t m = f->matte[i]; m != 0) {
          const std::uint32_t at = f->shade[i] * 3U;
          const std::uint32_t k = std::min(at / 255U, 2U);
          const std::uint32_t c = mix(colors[0x10 + k], colors[0x11 + k], (at - k * 255U) * 256U / 255U);
          const std::uint32_t i8 = m >= 128 ? (0x10U + (at + 127U) / 255U) << 24 : f->base[i] & 0xff000000U;
          f->pixels[i] = i8 | mix(f->base[i], c, m + (m >> 7));
        }
      }
      f->refined = true;
    }
    return true;
  };
  if (from_pack()) {
    return f;
  }
  if (moment != 0) {
    return load(file, index, width, height, std::move(f->lo), colors);
  }

  // The original's pixels.
  const bool holes = std::ranges::any_of(f->lo, [](std::int16_t v) { return v < 0; });
  f->alpha.assign(holes ? total : 0, 0);
  f->matte.clear();
  f->shade.clear();
  f->base.clear();
  for (int y = 0; y < f->height; ++y) {
    for (int x = 0; x < f->width; ++x) {
      const std::size_t i = static_cast<std::size_t>(y) * w + static_cast<std::size_t>(x);
      const std::uint32_t c = index_of(x, y) >> 24;
      f->pixels[i] = colors[c];
      if (holes && f->lo[static_cast<std::size_t>(y / kHdScale * width + x / kHdScale)] >= 0) {
        f->alpha[i] = 255;
      }
    }
  }
  f->refined = true;
  return f;
}

void HdStore::used(HdArt& art, std::size_t added) {
  if (const auto it = places_.find(&art); it != places_.end()) {
    recent_.splice(recent_.begin(), recent_, it->second);
  } else {
    recent_.push_front(&art);
    places_[&art] = recent_.begin();
  }
  in_memory_ += added;
  while (in_memory_ > kMemoryBudget && recent_.size() > 1) {
    HdArt* last = recent_.back();
    in_memory_ -= std::min(in_memory_, last->bytes());
    last->frames_ = {};
    places_.erase(last);
    recent_.pop_back();
  }
}

void HdStore::forget(HdArt& art) {
  const auto it = places_.find(&art);
  if (it == places_.end()) {
    return;
  }
  in_memory_ -= std::min(in_memory_, art.bytes());
  recent_.erase(it->second);
  places_.erase(it);
}

HdStore* hd_store() {
  if (!g_store) {
    const char* folder = std::getenv("OA_HD");
    g_store = folder != nullptr ? std::make_unique<HdStore>(folder) : nullptr;
  }
  return g_store->get();
}

void set_hd_store(std::unique_ptr<HdStore> store) { g_store = std::move(store); }

}  // namespace oa
