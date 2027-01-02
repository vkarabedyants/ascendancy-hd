// The HD art pack: a folder of pictures at `kHdScale` times the size of the
// game's, made on the player's computer from their own copy of the game
// (`hd/tools`). Per file of the original (`DATA\RACEFLAG.SHP`):
//
//     frames/raceflag_shp.hdp       its frames (below)
//     override/raceflag_shp/3.png   the player's own picture of frame 3
//     fonts/smfont.hdf              the glyphs of a font
//     film/intro65a/00001.jpg       the frames of a film
//     strings.txt                   the engine's own texts, translated
//
// A `.hdp` file (little-endian): "OAHD", u32 version (1), u32 count, then
// per frame u64 offset (0: none), u32 size; a frame is u32 width, height,
// flags (1: alpha, 2: race matte), strips, then the strips from top to
// bottom (all but the last of the same height) and the planes, each a u32
// size and its data: pictures in any format stb_image reads, planes as
// zlib streams of width x height bytes.
//
// Version 2 is for things of light, the explosions: `kHdMoments` pictures for
// each frame, all the frames' first ones, then all the second ones, and so
// on, which show it on its way to the next frame. With flag 4 a picture is
// light on black, its opacity made from its brightness; it may be larger than
// the original's frame, by the same margin on both sides.
//
// A frame missing from the pack is made from the original's pixels, so a
// partial pack is playable.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <list>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "core/hd_canvas.h"

namespace oa {

struct Shape;
struct HdGlobe;

// The pictures of a frame that has some between it and the next one: one for
// each tick it is shown.
inline constexpr int kHdMoments = 4;

// A picture ready to draw on the twin.
struct HdFrame {
  int width = 0;
  int height = 0;
  // How far the picture reaches beyond the original's frame, on each side.
  int margin_x = 0;
  int margin_y = 0;
  std::vector<std::uint32_t> pixels;  // 0xIIRRGGBB
  std::vector<std::uint8_t> alpha;    // empty when opaque everywhere

  // The race matte: how much of each pixel is race colour, and which of its
  // four shades (0..255 for 0x10..0x13); `pixels` holds the picture with
  // the original colours, `base` the picture without the race's part.
  std::vector<std::uint8_t> matte;
  std::vector<std::uint8_t> shade;
  std::vector<std::uint32_t> base;

  // Whether the palette indices follow the HD outlines (`refine`).
  bool refined = false;
  // The original's indices (-1: transparent), its size in `lo_width`.
  int lo_width = 0;
  int lo_height = 0;
  std::vector<std::int16_t> lo;

  // Halved copies, for the draws at a smaller scale (made when first used).
  std::vector<std::unique_ptr<HdFrame>> mips;
  // A planet's picture laid out flat (`hd_globe_of`, made when first used).
  std::shared_ptr<const std::vector<HdGlobe>> globe;

  std::size_t bytes() const;
  // Gives each pixel the index of the neighbouring original pixel whose
  // colour is closest to its own, so that the colour tables change along
  // the HD outlines rather than the original's squares.
  void refine(const HdColors& colors);
  // The copy halved `level` times (0: this one).
  const HdFrame& mip(int level);
};

// A font's glyphs: coverage at `kHdScale`, each the original's advance wide
// and `rows` high, from `top` twin pixels above the original's cell.
struct HdFont {
  int top = 0;
  int rows = 0;
  std::vector<std::vector<std::uint8_t>> glyphs;
};

class HdStore;

// The HD side of one frame of a shape table.
class HdArt {
 public:
  HdArt(HdStore& store, std::string file, std::size_t index) : store_(store), file_(std::move(file)), index_(index) {}

  ~HdArt();
  HdArt(const HdArt&) = delete;
  HdArt& operator=(const HdArt&) = delete;

  // The picture of `shape` (the frame this belongs to), decoded now unless
  // it still is in memory. `colors` are the palette's; `moment` is
  // `HdCanvas::moment`, of use only to the files with `kHdMoments`.
  std::shared_ptr<HdFrame> frame(const Shape& shape, const HdColors& colors, int moment = 0);

 private:
  friend class HdStore;
  HdStore& store_;
  std::string file_;
  std::size_t index_;
  std::size_t bytes() const;
  std::array<std::shared_ptr<HdFrame>, kHdMoments> frames_;
};

class HdStore {
 public:
  explicit HdStore(std::filesystem::path folder);

  const std::filesystem::path& folder() const { return folder_; }
  // Whether the pack has the frames of a file (`raceflag_shp`).
  bool has(std::string_view file) const;

  // The pack's name of a game file: `DATA\RACEFLAG.SHP` is `raceflag_shp`.
  static std::string key(std::string_view file);

  std::shared_ptr<const HdFont> font(std::string_view file, std::size_t count, int height,
                                     const std::vector<int>& widths) const;
  // The frame of `file` (a key) from the pack or the overrides, its indices
  // from `lo` (`width` x `height`, -1 for transparent); from `lo` alone
  // when the pack has none.
  std::shared_ptr<HdFrame> load(const std::string& file, std::size_t index, int width, int height,
                                std::vector<std::int16_t> lo, const HdColors& colors, int moment = 0);
  // The pictures a frame of the file has (1 or `kHdMoments`).
  int moments(std::string_view file) const;

 private:
  friend class HdArt;
  struct Entry {
    std::uint64_t offset = 0;
    std::uint32_t size = 0;
  };
  // Notes that `art` was drawn; frees the pictures unused for longest when
  // those in memory pass the budget.
  void used(HdArt& art, std::size_t added);
  void forget(HdArt& art);

  std::filesystem::path folder_;
  struct File {
    std::vector<Entry> entries;
    int moments = 1;
  };
  std::map<std::string, File, std::less<>> files_;
  std::list<HdArt*> recent_;
  std::map<HdArt*, std::list<HdArt*>::iterator> places_;
  std::size_t in_memory_ = 0;
};

// The program's pack, or null: no HD. Set before the first game file is
// read. (The tests take it from the environment variable OA_HD.)
HdStore* hd_store();
void set_hd_store(std::unique_ptr<HdStore> store);

// Decodes the picture in `data` (JPEG, PNG) into `width` x `height` pixels
// 0x00RRGGBB; empty when it cannot be read.
std::vector<std::uint32_t> decode_picture(const std::vector<std::uint8_t>& data, int& width, int& height);

}  // namespace oa
