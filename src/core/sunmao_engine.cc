#include "sunmao_engine.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <unordered_set>

namespace sunmao {

namespace {

std::string find_model_file(const std::string& dir, const std::string& filename) {
    std::vector<std::string> search_dirs;
    if (!dir.empty()) search_dirs.push_back(dir);
    if (const char* home = std::getenv("HOME")) {
        search_dirs.push_back(std::string(home) + "/.local/share/sunmao-ime");
    }
    search_dirs.push_back("/usr/local/share/sunmao-ime");
    search_dirs.push_back("/usr/share/sunmao-ime");
    search_dirs.push_back("models");

    for (const auto& d : search_dirs) {
        std::filesystem::path p = std::filesystem::path(d) / filename;
        if (std::filesystem::exists(p)) return p.string();
    }
    return "";
}

}  // namespace

SunmaoEngine::SunmaoEngine() = default;

SunmaoEngine::~SunmaoEngine() {
    wait_lm_ready();
    learner_.flush_ready(2000);
}

bool SunmaoEngine::init(const EngineConfig& cfg, bool async_lm) {
    cfg_ = cfg;
    if (!decoder_.load(cfg_.dict_path, cfg_.lm_path)) {
        return false;
    }

    std::string udict = cfg_.user_dict_path;
    if (udict.empty()) {
        if (const char* home = std::getenv("HOME")) {
            udict = std::string(home) + "/.local/share/sunmao-ime/user_learned.tsv";
        }
    }
    if (!udict.empty()) {
        learner_.load(udict);
    }

    auto load_lm_fn = [this]() {
        std::string gguf = find_model_file(cfg_.model_dir, "gpt2.gguf");
        std::string cmap = find_model_file(cfg_.model_dir, "charmap.tsv");
        if (!gguf.empty() && !cmap.empty()) {
            if (lm_.load(gguf, cfg_.threads, cfg_.kv_cap)) {
                reranker_.load_charmap(cmap, lm_);
                lm_ready_.store(true);
            }
        }
        std::string en_gguf = find_model_file(cfg_.model_dir, "gpt2-en.gguf");
        if (!en_gguf.empty()) {
            if (en_lm_.load(en_gguf, cfg_.threads, 512)) {
                en_lm_ready_.store(true);
            }
        }
    };

    if (async_lm) {
        lm_future_ = std::async(std::launch::async, load_lm_fn);
    } else {
        load_lm_fn();
    }
    return true;
}

void SunmaoEngine::wait_lm_ready() {
    if (lm_future_.valid()) {
        lm_future_.wait();
    }
}

void SunmaoEngine::set_scheme(PinyinScheme scheme) {
    cfg_.scheme = scheme;
    if (!raw_input_.empty()) recompute();
}

void SunmaoEngine::set_mode(InputMode mode) {
    if (cfg_.mode == mode) return;
    reset();
    cfg_.mode = mode;
    next_predictions_.clear();
    refresh_candidates();
}

void SunmaoEngine::toggle_mode() {
    set_mode(cfg_.mode == InputMode::Chinese ? InputMode::English : InputMode::Chinese);
}

void SunmaoEngine::update_config(const EngineConfig& cfg) {
    cfg_.scheme = cfg.scheme;
    cfg_.beam_width = cfg.beam_width;
    cfg_.tau = cfg.tau;
    cfg_.repick_tau = cfg.repick_tau;
    cfg_.repick = cfg.repick;
    cfg_.de_disambig = cfg.de_disambig;
    cfg_.auto_learn = cfg.auto_learn;
    if (!raw_input_.empty()) recompute();
}

bool SunmaoEngine::handle_char(char ch) {
    if (cfg_.mode == InputMode::English) {
        if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
            ((ch == '\'' || ch == '-') && !raw_input_.empty())) {
            raw_input_.push_back(ch);
            focus_block_ = -1;
            recompute();
            return true;
        }
        return false;
    }

    if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
        (ch == '\'' && !raw_input_.empty()) ||
        (ch == ';' && cfg_.scheme == PinyinScheme::MSPY && !raw_input_.empty())) {
        raw_input_.push_back(ch);
        focus_block_ = -1;
        recompute();
        return true;
    }
    return false;
}

bool SunmaoEngine::handle_backspace() {
    if (raw_input_.empty()) return false;
    raw_input_.pop_back();
    focus_block_ = -1;
    if (cfg_.mode == InputMode::Chinese) {
        auto new_syls = segment_pinyin(raw_input_, cfg_.scheme);
        frozen_blocks_.erase(
            std::remove_if(frozen_blocks_.begin(), frozen_blocks_.end(),
                           [&](const RerankBlock& b) { return b.syl_end > new_syls.size(); }),
            frozen_blocks_.end());
    }
    recompute();
    return true;
}

bool SunmaoEngine::handle_tab(bool shift) {
    if (cfg_.mode == InputMode::English) {
        if (!raw_input_.empty() && !en_completions_.empty()) {
            current_.sentence = en_completions_[0].word;
            return true;
        }
        return false;
    }
    if (raw_input_.empty() || current_.blocks.empty()) return false;
    int n = static_cast<int>(current_.blocks.size());
    if (focus_block_ < 0) {
        focus_block_ = shift ? (n - 1) : 0;
    } else {
        focus_block_ = shift ? ((focus_block_ - 1 + n) % n) : ((focus_block_ + 1) % n);
    }
    refresh_candidates();
    return true;
}

bool SunmaoEngine::handle_digit(int digit_1_to_9) {
    if (digit_1_to_9 < 1 || digit_1_to_9 > 9) return false;
    size_t idx = static_cast<size_t>(digit_1_to_9 - 1);

    if (cfg_.mode == InputMode::English) {
        if (raw_input_.empty()) {
            if (idx >= next_predictions_.size()) return false;
            current_.sentence = next_predictions_[idx].word;
            return true;
        }
        if (idx >= candidates_.size()) return false;
        current_.sentence = candidates_[idx].text;
        return true;
    }

    if (raw_input_.empty()) return false;
    if (idx >= candidates_.size()) return false;

    if (focus_block_ >= 0 && focus_block_ < static_cast<int>(current_.blocks.size())) {
        RerankBlock& blk = current_.blocks[focus_block_];
        blk.text = candidates_[idx].text;
        blk.frozen = true;
        blk.uncertain = false;

        bool found = false;
        for (auto& fb : frozen_blocks_) {
            if (fb.syl_start == blk.syl_start && fb.syl_end == blk.syl_end) {
                fb = blk;
                found = true;
                break;
            }
        }
        if (!found) frozen_blocks_.push_back(blk);

        recompute();
        if (!current_.blocks.empty()) {
            focus_block_ = (focus_block_ + 1 < static_cast<int>(current_.blocks.size()))
                               ? (focus_block_ + 1)
                               : -1;
        }
        refresh_candidates();
        return true;
    }

    current_.sentence = candidates_[idx].text;
    return true;
}

std::string SunmaoEngine::pick_candidate(size_t idx) {
    if (idx >= candidates_.size()) return "";

    if (cfg_.mode == InputMode::English) {
        std::string committed = candidates_[idx].text;
        committed.push_back(' ');
        append_en_context(committed);
        reset();
        next_predictions_.clear();
        refresh_candidates();
        return committed;
    }

    if (focus_block_ >= 0 && focus_block_ < static_cast<int>(current_.blocks.size())) {
        RerankBlock& blk = current_.blocks[focus_block_];
        blk.text = candidates_[idx].text;
        blk.frozen = true;
        blk.uncertain = false;

        bool found = false;
        for (auto& fb : frozen_blocks_) {
            if (fb.syl_start == blk.syl_start && fb.syl_end == blk.syl_end) {
                fb = blk;
                found = true;
                break;
            }
        }
        if (!found) frozen_blocks_.push_back(blk);

        recompute();
        if (!current_.blocks.empty()) {
            focus_block_ = (focus_block_ + 1 < static_cast<int>(current_.blocks.size()))
                               ? (focus_block_ + 1)
                               : -1;
        }
        refresh_candidates();
        return "";
    }

    const size_t consume = candidates_[idx].consume_bytes;
    const std::string text = candidates_[idx].text;
    if (consume > 0 && consume < raw_input_.size()) {
        record_chinese_commit(raw_input_.substr(0, consume), text, false);
        append_context(text);
        std::string rem = raw_input_.substr(consume);
        while (!rem.empty() && rem[0] == '\'') rem.erase(rem.begin());
        raw_input_ = std::move(rem);
        frozen_blocks_.clear();
        focus_block_ = -1;
        recompute();
        return text;
    }

    record_chinese_commit(raw_input_, text, true);
    append_context(text);
    reset();
    return text;
}

std::string SunmaoEngine::handle_space() {
    if (cfg_.mode == InputMode::English) {
        if (raw_input_.empty()) return "";
        std::string committed = current_.sentence.empty() ? raw_input_ : current_.sentence;
        committed.push_back(' ');
        append_en_context(committed);
        reset();
        next_predictions_.clear();
        refresh_candidates();
        return committed;
    }

    if (raw_input_.empty()) return "";
    std::string committed = current_.sentence.empty() ? raw_input_ : current_.sentence;
    record_chinese_commit(raw_input_, committed, true);
    append_context(committed);
    reset();
    return committed;
}

std::string SunmaoEngine::handle_english_punctuation(char punc) {
    std::string committed;
    if (!raw_input_.empty()) {
        committed = current_.sentence.empty() ? raw_input_ : current_.sentence;
    }
    committed.push_back(punc);
    if (punc == '.' || punc == '?' || punc == '!') {
        en_context_.clear();
        if (en_lm_ready_.load()) en_lm_.set_context("");
    } else {
        append_en_context(committed);
    }
    reset();
    next_predictions_.clear();
    refresh_candidates();
    return committed;
}

std::string SunmaoEngine::handle_enter() {
    if (raw_input_.empty()) return "";
    std::string committed = raw_input_;
    if (cfg_.mode == InputMode::English) {
        append_en_context(committed + " ");
    }
    reset();
    return committed;
}

void SunmaoEngine::reset() {
    raw_input_.clear();
    syllables_.clear();
    current_ = RerankResult{};
    frozen_blocks_.clear();
    focus_block_ = -1;
    candidates_.clear();
    en_completions_.clear();
    last_latency_ms_ = 0.0;
}

void SunmaoEngine::clear_context() {
    left_context_.clear();
    en_context_.clear();
    next_predictions_.clear();
    if (lm_ready_.load()) {
        lm_.set_context("");
    }
    if (en_lm_ready_.load()) {
        en_lm_.set_context("");
    }
}

void SunmaoEngine::notify_idle_backspace() {
    learner_.cancel_recent(2000);
}

void SunmaoEngine::record_chinese_commit(const std::string& pinyin_slice,
                                        const std::string& text,
                                        bool whole_sentence) {
    if (!cfg_.auto_learn || pinyin_slice.empty() || text.empty()) return;
    std::vector<BlockLearnPiece> blocks;
    if (whole_sentence && current_.blocks.size() > 1) {
        for (const auto& blk : current_.blocks) {
            if (blk.syl_end > blk.syl_start && blk.syl_end <= syllables_.size()) {
                size_t b0 = syllables_[blk.syl_start].start;
                size_t b1 = syllables_[blk.syl_end - 1].end;
                if (b1 > b0 && b1 <= raw_input_.size()) {
                    blocks.push_back({raw_input_.substr(b0, b1 - b0), blk.text});
                }
            }
        }
    }
    learner_.stage_commit(left_context_, pinyin_slice, text, blocks);
}
void SunmaoEngine::append_context(const std::string& text) {
    left_context_ += text;
    if (left_context_.size() > 256) {
        size_t pos = left_context_.size() - 192;
        while (pos < left_context_.size() && (static_cast<unsigned char>(left_context_[pos]) & 0xC0) == 0x80) {
            ++pos;
        }
        left_context_ = left_context_.substr(pos);
    }
    if (lm_ready_.load()) {
        lm_.set_context(left_context_);
    }
}

void SunmaoEngine::append_en_context(const std::string& text) {
    en_context_ += text;
    if (en_context_.size() > 256) {
        size_t pos = en_context_.find(' ', en_context_.size() - 192);
        if (pos != std::string::npos) {
            en_context_ = en_context_.substr(pos + 1);
        }
    }
    if (en_lm_ready_.load()) {
        en_lm_.set_context(en_context_);
    }
}

void SunmaoEngine::recompute() {
    if (cfg_.auto_learn) {
        learner_.flush_ready(2000);
    }
    if (raw_input_.empty()) {
        current_ = RerankResult{};
        syllables_.clear();
        candidates_.clear();
        en_completions_.clear();
        next_predictions_.clear();
        last_latency_ms_ = 0.0;
        return;
    }

    auto t0 = std::chrono::steady_clock::now();

    if (cfg_.mode == InputMode::English) {
        current_ = RerankResult{};
        current_.sentence = raw_input_;
        if (en_lm_ready_.load()) {
            en_completions_ = en_lm_.complete_prefix(raw_input_, 30);
        } else {
            en_completions_.clear();
        }
        refresh_candidates();
        auto t1 = std::chrono::steady_clock::now();
        last_latency_ms_ = std::chrono::duration<double, std::milli>(t1 - t0).count();
        return;
    }

    syllables_ = segment_pinyin(raw_input_, cfg_.scheme);
    std::string libime_py = to_libime_pinyin(syllables_);
    auto dec_sents = decoder_.decode(libime_py, 12);

    RerankConfig rcfg;
    rcfg.beam_width = cfg_.beam_width;
    rcfg.tau = cfg_.tau;
    rcfg.repick_tau = cfg_.repick_tau;
    rcfg.repick = cfg_.repick;
    rcfg.de_disambig = cfg_.de_disambig;

    if (lm_ready_.load()) {
        const UserLearner* lp = cfg_.auto_learn ? &learner_ : nullptr;
        current_ = reranker_.rerank(lm_, syllables_, dec_sents, frozen_blocks_, rcfg,
                                    lp, left_context_, raw_input_);
    } else if (!dec_sents.empty()) {
        current_ = RerankResult{};
        current_.sentence = dec_sents[0].text;
        for (const auto& b : dec_sents[0].blocks) {
            current_.blocks.push_back({b.text, "", b.syl_start, b.syl_end, 1.0f, false, false});
        }
        for (const auto& ds : dec_sents) current_.top_sentences.push_back(ds.text);
    } else {
        current_ = RerankResult{};
        current_.sentence = raw_input_;
    }

    refresh_candidates();

    auto t1 = std::chrono::steady_clock::now();
    last_latency_ms_ = std::chrono::duration<double, std::milli>(t1 - t0).count();
}

void SunmaoEngine::refresh_candidates() {
    candidates_.clear();

    if (cfg_.mode == InputMode::English) {
        if (raw_input_.empty()) {
            return;
        }
        std::unordered_set<std::string> seen;
        candidates_.push_back({raw_input_, ""});
        seen.insert(raw_input_);
        for (const auto& ec : en_completions_) {
            if (!seen.count(ec.word)) {
                seen.insert(ec.word);
                candidates_.push_back({ec.word, ec.is_typo_fix ? "纠错" : ""});
            }
        }
        return;
    }

    if (raw_input_.empty()) return;

    if (focus_block_ >= 0 && focus_block_ < static_cast<int>(current_.blocks.size())) {
        const auto& blk = current_.blocks[focus_block_];
        std::unordered_set<std::string> seen;
        auto push = [&](const std::string& txt, const std::string& cmt) {
            if (!txt.empty() && !seen.count(txt)) {
                seen.insert(txt);
                candidates_.push_back({txt, cmt, 0});
            }
        };

        push(blk.text, "当前");
        if (!blk.alt_text.empty()) {
            push(blk.alt_text, "GPT-2");
        }

        std::string slice_py;
        for (size_t s = blk.syl_start; s < blk.syl_end && s < syllables_.size(); ++s) {
            if (!slice_py.empty()) slice_py.push_back('\'');
            slice_py += syllables_[s].full_pinyin;
        }
        for (const auto& w : decoder_.decode_word(slice_py, 30)) {
            push(w, "");
        }
        if (blk.syl_end == blk.syl_start + 1 && blk.syl_start < syllables_.size() &&
            !syllables_[blk.syl_start].zrm_code.empty()) {
            for (const auto& ch : reranker_.charmap_chars(syllables_[blk.syl_start].zrm_code)) {
                push(ch, "");
                if (candidates_.size() >= 60) break;
            }
        }
        return;
    }

    // 0. Contextual collocations & spellings (scored jointly with GPT-2 in BeamReranker)
    std::unordered_set<std::string> seen;
    auto push_cand = [&](const std::string& txt, const std::string& cmt, size_t consume) {
        if (!txt.empty() && !seen.count(txt) && candidates_.size() < 60) {
            seen.insert(txt);
            candidates_.push_back({txt, cmt, consume});
        }
    };

    // 1. Whole-sentence candidates (jointly ranked by GPT-2 + UserLearner)
    for (size_t i = 0; i < current_.top_sentences.size(); ++i) {
        std::string cmt;
        if (cfg_.auto_learn && i == 0 &&
            learner_.score_bonus(left_context_, raw_input_, current_.top_sentences[i]) >= 1.5f) {
            cmt = "习得";
        }
        push_cand(current_.top_sentences[i], cmt, 0);
    }

    if (cfg_.auto_learn) {
        for (const auto& le : learner_.lookup_contextual(left_context_, raw_input_, 4)) {
            push_cand(le.text, "习得", 0);
        }
    }

    // 2. Prefix multi-syllable word candidates (e.g. first 2..4 syllables)
    if (syllables_.size() >= 2) {
        size_t max_k = std::min<size_t>(4, syllables_.size() - 1);
        for (size_t k = max_k; k >= 2; --k) {
            std::string prefix_py;
            for (size_t s = 0; s < k; ++s) {
                if (!prefix_py.empty()) prefix_py.push_back('\'');
                prefix_py += syllables_[s].full_pinyin;
            }
            size_t consume = syllables_[k - 1].end;
            for (const auto& w : decoder_.decode_word(prefix_py, 8)) {
                push_cand(w, "", consume);
            }
        }
    }

    // 3. Single-character candidates for the first syllable (libime + charmap.tsv)
    if (!syllables_.empty()) {
        size_t consume1 = (syllables_.size() > 1) ? syllables_[0].end : 0;
        for (const auto& w : decoder_.decode_word(syllables_[0].full_pinyin, 25)) {
            push_cand(w, "", consume1);
        }
        if (!syllables_[0].zrm_code.empty()) {
            for (const auto& ch : reranker_.charmap_chars(syllables_[0].zrm_code)) {
                push_cand(ch, "", consume1);
            }
        }
    }

    // 4. Raw English & mixed English AI completions
    push_cand(raw_input_, "EN", 0);
    if (en_lm_ready_.load() && raw_input_.size() >= 3) {
        auto en_cands = en_lm_.complete_prefix(raw_input_, 3);
        for (const auto& ec : en_cands) {
            push_cand(ec.word, "EN", 0);
        }
    }
}

EngineSnapshot SunmaoEngine::snapshot() const {
    EngineSnapshot snap;
    snap.mode = cfg_.mode;
    snap.raw_input = raw_input_;
    snap.sentence = current_.sentence;
    snap.blocks = current_.blocks;
    snap.focus_block = focus_block_;
    snap.candidates = candidates_;
    snap.next_predictions = next_predictions_;
    snap.last_latency_ms = last_latency_ms_;
    snap.lm_ready = lm_ready_.load();
    snap.en_lm_ready = en_lm_ready_.load();
    return snap;
}

RerankResult SunmaoEngine::evaluate_pinyin(const std::string& raw_pinyin, const std::string& left_context) {
    reset();
    set_mode(InputMode::Chinese);
    if (!left_context.empty() && lm_ready_.load()) {
        left_context_ = left_context;
        lm_.set_context(left_context);
    } else if (left_context.empty()) {
        clear_context();
    }
    raw_input_ = raw_pinyin;
    recompute();
    return current_;
}

}  // namespace sunmao
