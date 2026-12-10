#pragma once

#include <memory>
#include <string>
#include <vector>

namespace libime {
class PinyinIME;
}

namespace sunmao {

struct WordBlock {
    std::string text;
    size_t syl_start = 0;  // inclusive syllable index
    size_t syl_end = 0;    // exclusive syllable index
};

struct DecodedSentence {
    std::string text;
    std::vector<WordBlock> blocks;
    float libime_score = 0.0f;
};

// Wraps libime::PinyinIME + PinyinContext to produce Top-K whole-sentence
// candidates with word-block boundaries.
class ImeDecoder {
public:
    ImeDecoder();
    ~ImeDecoder();

    ImeDecoder(const ImeDecoder&) = delete;
    ImeDecoder& operator=(const ImeDecoder&) = delete;

    // Loads libime dictionary and language model.
    // Empty paths search standard Ubuntu/Linux paths.
    bool load(const std::string& dict_path = "", const std::string& lm_path = "");
#ifdef SUNMAO_USE_LIBIME
    bool is_loaded() const { return ime_ != nullptr; }
#else
    bool is_loaded() const { return true; }
#endif

    // Decodes a space/apostrophe-separated full-pinyin string and returns
    // up to `top_k` whole-sentence candidates with word-block segmentation.
    std::vector<DecodedSentence> decode(const std::string& full_pinyin, size_t top_k = 5) const;

    // Returns single-word / prefix candidates for a pinyin slice (used for block alternatives).
    std::vector<std::string> decode_word(const std::string& full_pinyin, size_t max_cands = 12) const;

private:
#ifdef SUNMAO_USE_LIBIME
    std::unique_ptr<libime::PinyinIME> ime_;
#endif
};

}  // namespace sunmao
