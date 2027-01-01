// Translations of the engine's own texts (the game's are in its files). The
// file is UTF-8 text: `English=translation` lines (`#` starts a comment),
// then, after a `[help]` line, the help topics of `ui/remake_help.cpp` in
// the format of `help.txt`. A line whose left side begins with `@` is a
// phrase with no English original (the research hints). Both are turned into Windows-1251, the encoding
// of the Ukrainian game files.
#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace oa {

// Loads the translations of the file `path` in place of those loaded; a
// warning when it cannot be
// read. To call before the windows are made.
void load_translations(const std::filesystem::path& path);

// Returns the translation of `english`, itself when there is none. The view
// stays valid for the program's life.
std::string_view tr(std::string_view english);

// Returns the translation's phrase `key` (`@...`), empty when there is none.
std::string_view tr_phrase(std::string_view key);

// The translated help topics, empty when there are none.
std::string_view translated_help();

// Returns the Windows-1251 text of `utf8` ('?' for what it has not).
std::string to_cp1251(std::string_view utf8);

}  // namespace oa
