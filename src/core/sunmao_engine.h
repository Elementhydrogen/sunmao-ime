#pragma once

#include "beam_reranker.h"
#include "english_lm.h"
#include "gpt2_tree_lm.h"
#include "ime_decoder.h"
#include "pinyin_map.h"
#include "user_learner.h"

#include <atomic>
#include <future>
#include <memory>
#include <string>
#include <vector>

namespace sunmao {

enum class InputMode {
    Chinese = 0,
    English = 1,
};

struct EngineConfig {
    PinyinScheme scheme = PinyinScheme::FullPinyin;
    InputMode mode = InputMode::Chinese;
    int beam_width = 16;
    int threads = 4;
    int kv_cap = 2048;
    float tau = 0.075f;
    float repick_tau = 0.20f;
    bool repick = true;
    bool de_disambig = true;
    bool auto_learn = true;
    std::string model_dir;   // directory containing gpt2.gguf, charmap.tsv, gpt2-en.gguf
    std::string dict_path;   // optional override for libime sc.dict
    std::string lm_path;     // optional override for libime zh_CN.lm
    std::string user_dict_path;  // optional override for user_learned.tsv
};

struct CandidateItem {
    std::string text;
    std::string comment;
    size_t consume_bytes = 0;  // 0 = full raw_input, >0 = partial prefix commit
};

struct EngineSnapshot {
    InputMode mode = InputMode::Chinese;
    std::string raw_input;
    std::string sentence;
    std::vector<RerankBlock> blocks;
    int focus_block = -1;  // -1 when no block is focused (whole-sentence mode)
    std::vector<CandidateItem> candidates;
    std::vector<EnglishCandidate> next_predictions;  // populated in English mode
    double last_latency_ms = 0.0;
    bool lm_ready = false;
    bool en_lm_ready = false;
};

class SunmaoEngine {
public:
    SunmaoEngine();
    ~SunmaoEngine();

    // Initializes libime synchronously and optionally loads GPT-2 LMs
    // synchronously (`async_lm == false`) or in a background thread (`async_lm == true`).
    bool init(const EngineConfig& cfg, bool async_lm = false);

    // Waits for async LM loading to complete (if started with async_lm=true).
    void wait_lm_ready();
    bool is_lm_ready() const { return lm_ready_.load(); }
    bool is_en_lm_ready() const { return en_lm_ready_.load(); }

    void set_scheme(PinyinScheme scheme);
    PinyinScheme scheme() const { return cfg_.scheme; }
    void set_mode(InputMode mode);
    void toggle_mode();
    InputMode mode() const { return cfg_.mode; }
    void update_config(const EngineConfig& cfg);

    // Input actions
    bool handle_char(char ch);          // returns true if consumed
    bool handle_backspace();            // returns true if consumed
    bool handle_tab(bool shift);        // cycles focus_block; returns true if consumed
    bool handle_digit(int digit_1_to_9);// picks candidate; returns true if handled
    std::string pick_candidate(size_t index);  // 0-based pick (supports partial commit & >9); returns committed text if any
    std::string handle_space();         // commits current sentence (or English word), returns committed text
    std::string handle_english_punctuation(char punc);  // commits word + punctuation in English mode
    std::string handle_enter();         // commits raw ASCII input, returns committed text
    void reset();                       // clears current preedit without touching left context
    void clear_context();               // resets committed left context
    void notify_idle_backspace();       // cancels recent pending learn if within 2s

    bool has_input() const { return !raw_input_.empty(); }
    EngineSnapshot snapshot() const;

    // Direct one-shot evaluation helper (useful for benchmarks / tests)
    RerankResult evaluate_pinyin(const std::string& raw_pinyin, const std::string& left_context = "");

    // Direct English LM access (useful for tests)
    EnglishLM& english_lm() { return en_lm_; }
    const EnglishLM& english_lm() const { return en_lm_; }

    UserLearner& user_learner() { return learner_; }
    const UserLearner& user_learner() const { return learner_; }

private:
    void recompute();
    void record_chinese_commit(const std::string& pinyin_slice, const std::string& text, bool whole_sentence);
    void append_context(const std::string& text);
    void append_en_context(const std::string& text);
    void refresh_candidates();

    EngineConfig cfg_;
    ImeDecoder decoder_;
    Gpt2TreeLM lm_;
    EnglishLM en_lm_;
    BeamReranker reranker_;
    UserLearner learner_;

    std::atomic<bool> lm_ready_{false};
    std::atomic<bool> en_lm_ready_{false};
    std::future<void> lm_future_;

    std::string raw_input_;
    std::string left_context_;
    std::string en_context_;
    std::vector<SyllableSpan> syllables_;
    RerankResult current_;
    std::vector<RerankBlock> frozen_blocks_;
    int focus_block_ = -1;
    std::vector<CandidateItem> candidates_;
    std::vector<EnglishCandidate> en_completions_;
    std::vector<EnglishCandidate> next_predictions_;
    double last_latency_ms_ = 0.0;
};

}  // namespace sunmao
