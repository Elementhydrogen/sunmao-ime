#pragma once

#include "gpt2_tree_lm.h"
#include "ime_decoder.h"
#include "pinyin_map.h"
#include "user_learner.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace sunmao {

struct RerankBlock {
    std::string text;
    std::string alt_text;
    size_t syl_start = 0;
    size_t syl_end = 0;
    float share = 1.0f;
    bool uncertain = false;  // "orange" flag when share < tau
    bool frozen = false;     // user-picked block, protected from repick
};

struct RerankConfig {
    int beam_width = 16;
    float tau = 0.075f;
    float repick_tau = 0.20f;
    bool repick = true;
    bool de_disambig = true;
};

struct RerankResult {
    std::string sentence;
    std::vector<RerankBlock> blocks;
    std::vector<std::string> top_sentences;  // combined & sorted by GPT-2 score
};

class BeamReranker {
public:
    BeamReranker() = default;

    // Loads `charmap.tsv` (each line: `zrm_code \t chars`) and resolves token IDs in `lm`.
    bool load_charmap(const std::string& charmap_path, const Gpt2TreeLM& lm);
    bool is_charmap_loaded() const { return !charmap_.empty(); }

    // Returns all characters registered for a 2-letter ZRM code in charmap.tsv.
    std::vector<std::string> charmap_chars(const std::string& zrm_code) const;

    // Reranks `decoder_sentences` using `lm` + GPT-2 beam search over `syllables`.
    // `frozen_blocks` (optional) preserves user-selected blocks at matching syllable spans.
    RerankResult rerank(Gpt2TreeLM& lm,
                        const std::vector<SyllableSpan>& syllables,
                        const std::vector<DecodedSentence>& decoder_sentences,
                        const std::vector<RerankBlock>& frozen_blocks,
                        const RerankConfig& cfg,
                        const UserLearner* learner = nullptr,
                        const std::string& left_context = "",
                        const std::string& raw_pinyin = "") const;

private:
    struct CharEntry {
        std::string ch;
        int tok_id = -1;
    };

    std::unordered_map<std::string, std::vector<CharEntry>> charmap_;
};

}  // namespace sunmao
