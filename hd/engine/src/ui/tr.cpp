#include "ui/tr.h"

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <map>

#include "core/log.h"

namespace oa {

namespace {

struct Translations {
  std::map<std::string, std::string, std::less<>> texts;
  std::string help;
};

Translations& translations() {
  static Translations t;
  return t;
}

}  // namespace

std::string to_cp1251(std::string_view utf8) {
  std::string out;
  for (std::size_t i = 0; i < utf8.size();) {
    const auto b = static_cast<unsigned char>(utf8[i]);
    const std::size_t n = b < 0x80 ? 1 : b < 0xe0 ? 2 : b < 0xf0 ? 3 : 4;
    std::uint32_t c = n == 1 ? b : b & (0xffU >> (n + 1));
    for (std::size_t k = 1; k < n && i + k < utf8.size(); ++k) {
      c = (c << 6) | (static_cast<unsigned char>(utf8[i + k]) & 0x3fU);
    }
    i += n;
    if (c < 0x80) {
      out.push_back(static_cast<char>(c));
    } else if (c >= 0x410 && c <= 0x44f) {
      out.push_back(static_cast<char>(static_cast<unsigned char>(c - 0x410 + 0xc0)));
    } else {
      static const std::map<std::uint32_t, unsigned char> kOthers = {
          {0x404, 0xaa}, {0x454, 0xba}, {0x406, 0xb2}, {0x456, 0xb3},
          {0x407, 0xaf}, {0x457, 0xbf}, {0x490, 0xa5}, {0x491, 0xb4}};
      const auto it = kOthers.find(c);
      out.push_back(it == kOthers.end() ? '?' : static_cast<char>(it->second));
    }
  }
  return out;
}

void load_translations(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    log_warning("cannot read the translations {}", path.string());
    return;
  }
  std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
  if (text.starts_with("\xef\xbb\xbf")) {
    text.erase(0, 3);
  }
  std::erase(text, '\r');
  Translations& t = translations();
  t = Translations{};
  std::size_t pos = 0;
  while (pos < text.size()) {
    const std::size_t end = std::min(text.find('\n', pos), text.size());
    const std::string_view line = std::string_view(text).substr(pos, end - pos);
    pos = end + 1;
    if (line == "[help]") {
      t.help = pos < text.size() ? to_cp1251(std::string_view(text).substr(pos)) : std::string();
      break;
    }
    const std::size_t equal = line.find('=');
    if (line.starts_with('#') || equal == std::string_view::npos) {
      continue;
    }
    t.texts[std::string(line.substr(0, equal))] = to_cp1251(line.substr(equal + 1));
  }
}

std::string_view tr(std::string_view english) {
  const auto& texts = translations().texts;
  const auto it = texts.find(english);
  return it == texts.end() ? english : std::string_view(it->second);
}

std::string_view tr_phrase(std::string_view key) {
  const auto& texts = translations().texts;
  const auto it = texts.find(key);
  return it == texts.end() ? std::string_view() : std::string_view(it->second);
}

std::string_view translated_help() { return translations().help; }

}  // namespace oa
