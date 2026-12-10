#pragma once

#include <string>
#include <utility>
#include <vector>

namespace sunmao {

enum class PinyinScheme {
    FullPinyin = 0,
    Ziranma = 1,
    Flypy = 2,
    MSPY = 3,
    Sogou = 4,
};

struct SyllableSpan {
    std::string full_pinyin;  // e.g. "jin" or "n" (if abbrev)
    std::string zrm_code;     // 2-letter Ziranma code, e.g. "jb", or "" if incomplete/abbrev
    size_t start = 0;         // byte offset in input
    size_t end = 0;           // byte offset in input (exclusive)
    bool is_abbrev = false;   // true if only initial/partial (not a complete syllable)
};

// Returns true if `syl` is a valid full pinyin syllable (normalized lowercase).
bool is_valid_full_pinyin(const std::string& syl);

// Converts a full pinyin syllable (e.g. "zhang", "lv", "er") to its 2-letter
// canonical Ziranma code (e.g. "vh", "lv", "er"). Returns "" if invalid.
std::string full_pinyin_to_zrm(const std::string& syl);

// Converts a 2-letter double-pinyin syllable in `scheme` to:
// - canonical 2-letter Ziranma code
// - full pinyin syllable (for libime)
// Returns false if the 2-letter code is not valid in that scheme.
bool double_pinyin_to_zrm_and_full(PinyinScheme scheme,
                                   const std::string& dp_code,
                                   std::string* out_zrm,
                                   std::string* out_full);

// Segments a raw input string according to `scheme`.
// Handles apostrophe delimiters `'`, complete syllables, and trailing partial/abbrev syllables.
std::vector<SyllableSpan> segment_pinyin(const std::string& input, PinyinScheme scheme);

// Converts a segmented input into a space-separated full pinyin string suitable for libime.
std::string to_libime_pinyin(const std::vector<SyllableSpan>& spans);

}  // namespace sunmao
