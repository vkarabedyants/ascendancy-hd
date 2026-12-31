// The HD pictures of a film of the art pack (`film/<name>.hdm`), and its
// subtitles in the pack's letters.
#pragma once

#include <cstdint>
#include <fstream>
#include <memory>
#include <string_view>
#include <vector>

#include "assets/fnt.h"
#include "core/hd_canvas.h"

namespace oa {

class HdFilm {
 public:
  // The pack's pictures of the film `file`, null without them.
  static std::unique_ptr<HdFilm> open(std::string_view file);

  // Draws frame `n` on the twin; nothing past the last one.
  void draw(HdCanvas& hd, int n);
  // Writes a subtitle at (x, y), after wiping the rows it takes.
  static void draw_text(HdCanvas& hd, const Font& font, std::string_view text, int x, int y);

 private:
  struct Entry {
    std::uint64_t offset;
    std::uint32_t size;
  };
  std::ifstream in_;
  std::vector<Entry> frames_;
  int x_ = 0;
  int y_ = 0;
  int width_ = 0;
  int height_ = 0;
};

}  // namespace oa
