#include "english_lm.h"

#include <algorithm>
#include <cctype>
#include <unordered_set>

namespace sunmao {

namespace {

const std::string kGpt2Space = "\xC4\xA0";  // UTF-8 for U+0120 'Ġ'

bool is_ascii_alpha(const std::string& s) {
    if (s.empty()) return false;
    for (unsigned char c : s) {
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'))) return false;
    }
    return true;
}

std::string to_lower(const std::string& s) {
    std::string out = s;
    for (char& c : out) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

int edit_distance_1_or_2(const std::string& a, const std::string& b) {
    int la = static_cast<int>(a.size());
    int lb = static_cast<int>(b.size());
    if (std::abs(la - lb) > 1) return 99;
    if (la == lb) {
        int diff = 0;
        for (int i = 0; i < la; ++i) {
            if (a[i] != b[i]) ++diff;
        }
        if (diff <= 1) return diff;
        // Check single adjacent transposition (e.g. "teh" <-> "the")
        for (int i = 0; i + 1 < la; ++i) {
            if (a[i] == b[i + 1] && a[i + 1] == b[i]) {
                std::string sw = a;
                std::swap(sw[i], sw[i + 1]);
                if (sw == b) return 1;
            }
        }
        return 99;
    }
    // Insertion / deletion of 1 char
    const std::string& sh = la < lb ? a : b;
    const std::string& lg = la < lb ? b : a;
    size_t i = 0, j = 0;
    bool skipped = false;
    while (i < sh.size() && j < lg.size()) {
        if (sh[i] == lg[j]) {
            ++i;
            ++j;
        } else {
            if (skipped) return 99;
            skipped = true;
            ++j;
        }
    }
    return 1;
}

std::string apply_case(const std::string& candidate, const std::string& prefix) {
    if (prefix.empty() || candidate.empty()) return candidate;
    std::string out = candidate;
    bool all_upper = prefix.size() >= 2;
    for (unsigned char c : prefix) {
        if (!std::isupper(c)) {
            all_upper = false;
            break;
        }
    }
    if (all_upper) {
        for (char& c : out) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        return out;
    }
    if (std::isupper(static_cast<unsigned char>(prefix[0]))) {
        out[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(out[0])));
    }
    return out;
}

}  // namespace

bool EnglishLM::load(const std::string& model_path, int threads, int cap) {
    if (!lm_.load(model_path, threads, cap)) return false;

    space_words_.clear();
    plain_words_.clear();
    bpe_lookup_.clear();

    const auto& toks = lm_.tokens();
    bpe_lookup_.reserve(toks.size());

    for (size_t i = 0; i < toks.size(); ++i) {
        const std::string& t = toks[i];
        bpe_lookup_[t] = static_cast<int>(i);

        if (t.size() > 2 && t.compare(0, 2, kGpt2Space) == 0) {
            std::string w = t.substr(2);
            if (is_ascii_alpha(w)) {
                space_words_.push_back({to_lower(w), w, static_cast<int>(i)});
            }
        } else if (is_ascii_alpha(t)) {
            plain_words_.push_back({to_lower(t), t, static_cast<int>(i)});
        }
    }

    lm_.set_context_ids({});
    return true;
}

std::vector<int> EnglishLM::tokenize_english(const std::string& text) const {
    std::vector<int> ids;
    if (text.empty()) return ids;

    // Convert spaces to Ġ and greedy-longest-match against GPT-2 BPE vocab
    std::string norm;
    norm.reserve(text.size() * 2);
    for (char c : text) {
        if (c == ' ') norm += kGpt2Space;
        else norm.push_back(c);
    }

    size_t i = 0;
    while (i < norm.size()) {
        size_t max_len = std::min<size_t>(24, norm.size() - i);
        int found = -1;
        size_t found_len = 0;
        for (size_t len = max_len; len >= 1; --len) {
            auto it = bpe_lookup_.find(norm.substr(i, len));
            if (it != bpe_lookup_.end()) {
                found = it->second;
                found_len = len;
                break;
            }
        }
        if (found >= 0) {
            ids.push_back(found);
            i += found_len;
        } else {
            ++i;
        }
    }
    return ids;
}

void EnglishLM::set_context(const std::string& text) {
    if (!lm_.is_loaded()) return;
    // Trim trailing spaces so GPT-2 predicts the next `Ġ<word>` cleanly
    std::string trimmed = text;
    while (!trimmed.empty() && trimmed.back() == ' ') {
        trimmed.pop_back();
    }
    if (trimmed == context_text_) return;
    context_text_ = trimmed;
    lm_.set_context_ids(tokenize_english(context_text_));
}

std::vector<EnglishCandidate> EnglishLM::predict_next(size_t top_k) const {
    std::vector<EnglishCandidate> out;
    if (!lm_.is_loaded()) return out;

    int root = lm_.context_root();
    if (root < 0) return out;

    const auto& pool = context_text_.empty() ? plain_words_ : space_words_;
    std::vector<EnglishCandidate> cands;
    cands.reserve(256);

    for (const auto& w : pool) {
        if (w.lower.size() < 2) continue;
        float lp = lm_.log_prob(root, w.tok_id);
        cands.push_back({w.orig, lp, false});
    }

    std::sort(cands.begin(), cands.end(),
              [](const EnglishCandidate& a, const EnglishCandidate& b) { return a.score > b.score; });

    std::unordered_set<std::string> seen;
    for (auto& c : cands) {
        std::string lw = to_lower(c.word);
        if (!seen.count(lw)) {
            seen.insert(lw);
            out.push_back(std::move(c));
            if (out.size() >= top_k) break;
        }
    }
    return out;
}

std::vector<EnglishCandidate> EnglishLM::complete_prefix(const std::string& prefix,
                                                         size_t top_k) const {
    std::vector<EnglishCandidate> out;
    if (!lm_.is_loaded()) return out;
    if (prefix.empty()) return predict_next(top_k);

    int root = lm_.context_root();
    if (root < 0) return out;

    std::string p_low = to_lower(prefix);
    const auto& pool = context_text_.empty() ? plain_words_ : space_words_;

    std::vector<EnglishCandidate> matches;
    for (const auto& w : pool) {
        if (w.lower.size() >= p_low.size() &&
            w.lower.compare(0, p_low.size(), p_low) == 0) {
            float lp = lm_.log_prob(root, w.tok_id);
            matches.push_back({apply_case(w.orig, prefix), lp, false});
        }
    }

    // Typo fallback: check edit-distance 1 when exact prefix matches are empty or fewer than top_k
    if ((matches.empty() || matches.size() < top_k) && p_low.size() >= 2) {
        for (const auto& w : pool) {
            if (edit_distance_1_or_2(p_low, w.lower) == 1) {
                float lp = lm_.log_prob(root, w.tok_id) - 2.0f;
                matches.push_back({apply_case(w.orig, prefix), lp, true});
            }
        }
    }

    std::sort(matches.begin(), matches.end(),
              [](const EnglishCandidate& a, const EnglishCandidate& b) { return a.score > b.score; });

    std::unordered_set<std::string> seen;
    for (auto& m : matches) {
        std::string lw = to_lower(m.word);
        if (!seen.count(lw)) {
            seen.insert(lw);
            out.push_back(std::move(m));
            if (out.size() >= top_k) break;
        }
    }
    return out;
}

}  // namespace sunmao
