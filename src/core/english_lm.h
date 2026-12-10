#pragma once

#include "gpt2_tree_lm.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace sunmao {

struct EnglishCandidate {
    std::string word;
    float score = 0.0f;
    bool is_typo_fix = false;
};

// English GPT-2 language model wrapper for context-aware prefix completion,
// next-word prediction, and edit-distance-1 typo correction.
class EnglishLM {
public:
    EnglishLM() = default;

    bool load(const std::string& model_path, int threads = 4, int cap = 512);
    bool is_loaded() const { return lm_.is_loaded(); }

    // Updates left-context text (e.g. committed English words).
    void set_context(const std::string& text);

    // Predicts most likely next words given current context.
    std::vector<EnglishCandidate> predict_next(size_t top_k = 5) const;

    // Completes `prefix` ranked by GPT-2 contextual probability.
    // Falls back to edit-distance-1 typo correction if no exact prefix matches.
    std::vector<EnglishCandidate> complete_prefix(const std::string& prefix,
                                                  size_t top_k = 6) const;

private:
    struct WordEntry {
        std::string lower;
        std::string orig;
        int tok_id = -1;
    };

    std::vector<int> tokenize_english(const std::string& text) const;

    Gpt2TreeLM lm_;
    std::vector<WordEntry> space_words_;  // Ġ<alpha> tokens (preceded by space)
    std::vector<WordEntry> plain_words_;  // <alpha> tokens (start of text)
    std::unordered_map<std::string, int> bpe_lookup_;
    std::string context_text_;
};

}  // namespace sunmao
