#include "beam_reranker.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <limits>
#include <sstream>
#include <unordered_set>

namespace sunmao {

namespace {

std::vector<std::string> split_utf8_chars(const std::string& s) {
    std::vector<std::string> out;
    size_t i = 0;
    while (i < s.size()) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        size_t len = 1;
        if ((c & 0x80) == 0) len = 1;
        else if ((c & 0xE0) == 0xC0) len = 2;
        else if ((c & 0xF0) == 0xE0) len = 3;
        else if ((c & 0xF8) == 0xF0) len = 4;
        if (i + len > s.size()) len = s.size() - i;
        out.push_back(s.substr(i, len));
        i += len;
    }
    return out;
}

// Normalizes homograph variants that count as the same text for share calculation.
std::string normalize_equiv(const std::string& s) {
    auto chars = split_utf8_chars(s);
    std::string out;
    for (size_t i = 0; i < chars.size(); ++i) {
        const std::string& c = chars[i];
        if (c == "她" || c == "它") out += "他";
        else if (c == "地" || c == "得") out += "的";
        else if (c == "它" && i > 0 && chars[i - 1] == "其") out += "他";
        else out += c;
    }
    return out;
}

float score_token_seq(Gpt2TreeLM& lm, const std::vector<int>& tok_ids) {
    if (tok_ids.empty()) return 0.0f;
    if (lm.size() + static_cast<int>(tok_ids.size()) + 16 >= lm.capacity()) {
        lm.clear_candidates();
    }
    int cur = lm.context_root();
    float total = 0.0f;
    for (size_t i = 0; i < tok_ids.size(); ++i) {
        if (cur < 0) return -100.0f;
        lm.flush();
        total += lm.log_prob(cur, tok_ids[i]);
        int next = lm.add_node(cur, tok_ids[i]);
        if (next < 0) return total - 10.0f;
        cur = next;
    }
    return total;
}

}  // namespace

bool BeamReranker::load_charmap(const std::string& charmap_path, const Gpt2TreeLM& lm) {
    std::ifstream ifs(charmap_path);
    if (!ifs.is_open()) return false;

    charmap_.clear();
    std::string line;
    while (std::getline(ifs, line)) {
        if (line.empty() || line[0] == '#') continue;
        size_t tab = line.find('\t');
        if (tab == std::string::npos) continue;
        std::string code = line.substr(0, tab);
        std::string chars_str = line.substr(tab + 1);
        if (!chars_str.empty() && chars_str.back() == '\r') chars_str.pop_back();

        auto chars = split_utf8_chars(chars_str);
        std::vector<CharEntry> entries;
        entries.reserve(chars.size());
        for (const auto& ch : chars) {
            int tid = lm.vocab_token_id(ch);
            if (tid >= 0) {
                entries.push_back({ch, tid});
            }
        }
        if (!entries.empty()) {
            charmap_[code] = std::move(entries);
        }
    }
    return !charmap_.empty();
}

std::vector<std::string> BeamReranker::charmap_chars(const std::string& zrm_code) const {
    std::vector<std::string> out;
    auto it = charmap_.find(zrm_code);
    if (it == charmap_.end()) return out;
    out.reserve(it->second.size());
    for (const auto& e : it->second) {
        out.push_back(e.ch);
    }
    return out;
}

RerankResult BeamReranker::rerank(Gpt2TreeLM& lm,
                                  const std::vector<SyllableSpan>& syllables,
                                  const std::vector<DecodedSentence>& decoder_sentences,
                                  const std::vector<RerankBlock>& frozen_blocks,
                                  const RerankConfig& cfg,
                                  const UserLearner* learner,
                                  const std::string& left_context,
                                  const std::string& raw_pinyin) const {
    RerankResult result;
    if (syllables.empty()) return result;

    // Fallback if LM or charmap is not loaded yet
    if (!lm.is_loaded() || charmap_.empty()) {
        if (decoder_sentences.empty()) return result;
        const auto& top = decoder_sentences[0];
        result.sentence = top.text;
        for (const auto& b : top.blocks) {
            result.blocks.push_back({b.text, "", b.syl_start, b.syl_end, 1.0f, false, false});
        }
        for (const auto& ds : decoder_sentences) {
            result.top_sentences.push_back(ds.text);
        }
        return result;
    }

    // Count leading complete syllables with valid ZRM code
    size_t n_complete = 0;
    while (n_complete < syllables.size() && !syllables[n_complete].is_abbrev &&
           !syllables[n_complete].zrm_code.empty()) {
        ++n_complete;
    }

    // Ensure tree has room; clear candidate subtree if close to capacity
    if (lm.size() + static_cast<int>(n_complete) * cfg.beam_width + 64 >= lm.capacity()) {
        lm.clear_candidates();
    }

    struct ScoredSentence {
        std::vector<std::string> chars;  // length == n_complete
        std::string text;                // full text (for n_complete syllables)
        float score = -1e9f;
    };

    std::vector<ScoredSentence> pool;
    std::unordered_set<std::string> seen_texts;

    // 1. Score libime top decoder sentences on the prefix tree
    for (const auto& ds : decoder_sentences) {
        auto chars = split_utf8_chars(ds.text);
        if (chars.size() < n_complete) continue;
        chars.resize(n_complete);

        std::vector<int> tids;
        tids.reserve(n_complete);
        bool ok = true;
        std::string prefix_text;
        for (size_t i = 0; i < n_complete; ++i) {
            int tid = lm.vocab_token_id(chars[i]);
            if (tid < 0) {
                ok = false;
                break;
            }
            tids.push_back(tid);
            prefix_text += chars[i];
        }
        if (!ok || seen_texts.count(prefix_text)) continue;
        seen_texts.insert(prefix_text);

        float sc = score_token_seq(lm, tids);
        pool.push_back({std::move(chars), std::move(prefix_text), sc});
    }

    // 1b. Inject learned contextual collocations & spellings into GPT-2 scoring pool
    if (learner && !raw_pinyin.empty() && n_complete > 0) {
        auto learned = learner->lookup_contextual(left_context, raw_pinyin, 5);
        for (const auto& le : learned) {
            auto chars = split_utf8_chars(le.text);
            if (chars.size() != n_complete) continue;
            if (seen_texts.count(le.text)) continue;

            std::vector<int> tids;
            tids.reserve(n_complete);
            bool ok = true;
            for (size_t i = 0; i < n_complete; ++i) {
                int tid = lm.vocab_token_id(chars[i]);
                if (tid < 0) {
                    ok = false;
                    break;
                }
                tids.push_back(tid);
            }
            if (!ok) continue;
            seen_texts.insert(le.text);
            float sc = score_token_seq(lm, tids);
            pool.push_back({std::move(chars), le.text, sc});
        }
    }

    // 2. Run GPT-2 Beam Search over the n_complete ZRM syllables
    if (n_complete > 0 && cfg.beam_width > 0) {
        struct BeamItem {
            int node_id = -1;
            float score = 0.0f;
            std::vector<std::string> chars;
        };
        std::vector<BeamItem> beam;
        beam.push_back({lm.context_root(), 0.0f, {}});

        for (size_t step = 0; step < n_complete; ++step) {
            auto it = charmap_.find(syllables[step].zrm_code);
            if (it == charmap_.end() || it->second.empty()) {
                beam.clear();
                break;
            }
            const auto& entries = it->second;
            std::vector<int> cand_tids;
            cand_tids.reserve(entries.size());
            for (const auto& e : entries) cand_tids.push_back(e.tok_id);

            // Check capacity before expanding
            if (lm.size() + static_cast<int>(beam.size()) * 4 >= lm.capacity()) {
                break;
            }

            lm.flush();

            struct NextCand {
                size_t parent_idx;
                size_t entry_idx;
                float score;
            };
            std::vector<NextCand> next_cands;
            next_cands.reserve(beam.size() * std::min<size_t>(entries.size(), cfg.beam_width));

            for (size_t bi = 0; bi < beam.size(); ++bi) {
                if (beam[bi].node_id < 0) continue;
                auto lps = lm.log_probs(beam[bi].node_id, cand_tids);
                // Keep top `beam_width` per beam item
                std::vector<std::pair<float, size_t>> local;
                local.reserve(lps.size());
                for (size_t ei = 0; ei < lps.size(); ++ei) {
                    local.emplace_back(beam[bi].score + lps[ei], ei);
                }
                size_t keep = std::min<size_t>(local.size(), cfg.beam_width);
                std::partial_sort(local.begin(), local.begin() + keep, local.end(),
                                  [](const auto& a, const auto& b) { return a.first > b.first; });
                for (size_t k = 0; k < keep; ++k) {
                    next_cands.push_back({bi, local[k].second, local[k].first});
                }
            }

            size_t keep_total = std::min<size_t>(next_cands.size(), cfg.beam_width);
            std::partial_sort(next_cands.begin(), next_cands.begin() + keep_total, next_cands.end(),
                              [](const auto& a, const auto& b) { return a.score > b.score; });

            std::vector<BeamItem> next_beam;
            next_beam.reserve(keep_total);
            for (size_t k = 0; k < keep_total; ++k) {
                const auto& nc = next_cands[k];
                const auto& parent = beam[nc.parent_idx];
                const auto& entry = entries[nc.entry_idx];
                int nid = lm.add_node(parent.node_id, entry.tok_id);
                if (nid < 0) continue;

                BeamItem item;
                item.node_id = nid;
                item.score = nc.score;
                item.chars = parent.chars;
                item.chars.push_back(entry.ch);
                next_beam.push_back(std::move(item));
            }
            beam = std::move(next_beam);
            if (beam.empty()) break;
        }

        for (auto& b : beam) {
            if (b.chars.size() != n_complete) continue;
            std::string txt;
            for (const auto& c : b.chars) txt += c;
            if (!seen_texts.count(txt)) {
                seen_texts.insert(txt);
                pool.push_back({std::move(b.chars), std::move(txt), b.score});
            }
        }
    }

    // 2b. Jointly combine GPT-2 log-prob with learned contextual collocation & spelling bonuses
    if (learner && !raw_pinyin.empty()) {
        for (auto& ps : pool) {
            ps.score += learner->score_bonus(left_context, raw_pinyin, ps.text);
            if (!decoder_sentences.empty()) {
                const auto& ref_blocks = decoder_sentences[0].blocks;
                for (size_t bi = 0; bi < ref_blocks.size(); ++bi) {
                    const auto& b = ref_blocks[bi];
                    if (b.syl_end <= ps.chars.size() && b.syl_end <= syllables.size()) {
                        std::string slice_txt;
                        for (size_t s = b.syl_start; s < b.syl_end; ++s) slice_txt += ps.chars[s];
                        std::string slice_py;
                        for (size_t s = b.syl_start; s < b.syl_end; ++s) slice_py += syllables[s].full_pinyin;
                        std::string prev_ctx = left_context;
                        if (b.syl_start > 0) {
                            prev_ctx.clear();
                            size_t c0 = b.syl_start > 2 ? b.syl_start - 2 : 0;
                            for (size_t s = c0; s < b.syl_start; ++s) prev_ctx += ps.chars[s];
                        }
                        ps.score += 0.5f * learner->score_bonus(prev_ctx, slice_py, slice_txt);
                    }
                }
            }
        }
    }

    // Sort pool by joint GPT-2 + learner score descending
    std::sort(pool.begin(), pool.end(),
              [](const ScoredSentence& a, const ScoredSentence& b) { return a.score > b.score; });

    // 3. Softmax over pool scores
    std::vector<float> probs(pool.size(), 0.0f);
    if (!pool.empty()) {
        float mx = pool[0].score;
        double sum = 0.0;
        for (size_t i = 0; i < pool.size(); ++i) {
            probs[i] = std::exp(pool[i].score - mx);
            sum += probs[i];
        }
        if (sum > 0.0) {
            for (size_t i = 0; i < pool.size(); ++i) probs[i] /= static_cast<float>(sum);
        }
    }

    // 4. Build initial blocks from decoder's top sentence, or pure GPT-2 beam if no decoder (e.g. Android)
    DecodedSentence synthetic_base;
    if (decoder_sentences.empty()) {
        if (pool.empty()) return result;
        synthetic_base.text = pool[0].text;
        // Group into 2-char blocks (or 1-char trailing) so Tab-jump works smoothly
        for (size_t s = 0; s < pool[0].chars.size();) {
            size_t len = (s + 2 <= pool[0].chars.size()) ? 2 : 1;
            std::string w;
            for (size_t k = 0; k < len; ++k) w += pool[0].chars[s + k];
            synthetic_base.blocks.push_back({w, s, s + len});
            s += len;
        }
    }
    const auto& base_ds = decoder_sentences.empty() ? synthetic_base : decoder_sentences[0];
    result.blocks.reserve(base_ds.blocks.size());
    for (const auto& b : base_ds.blocks) {
        RerankBlock rb;
        rb.text = b.text;
        rb.syl_start = b.syl_start;
        rb.syl_end = b.syl_end;

        // Check if frozen by user
        for (const auto& fb : frozen_blocks) {
            if (fb.frozen && fb.syl_start == b.syl_start && fb.syl_end == b.syl_end) {
                rb.text = fb.text;
                rb.frozen = true;
                break;
            }
        }

        // Compute block share & best alternative over `pool`
        if (b.syl_end <= n_complete && !pool.empty()) {
            std::unordered_map<std::string, float> text_shares;
            std::unordered_map<std::string, std::string> equiv_to_raw;
            for (size_t pi = 0; pi < pool.size(); ++pi) {
                std::string slice;
                for (size_t s = b.syl_start; s < b.syl_end; ++s) {
                    slice += pool[pi].chars[s];
                }
                std::string eq = normalize_equiv(slice);
                text_shares[eq] += probs[pi];
                if (!equiv_to_raw.count(eq)) equiv_to_raw[eq] = slice;
            }

            std::string cur_eq = normalize_equiv(rb.text);
            rb.share = text_shares[cur_eq];

            std::string best_eq;
            float best_share = -1.0f;
            for (const auto& kv : text_shares) {
                if (kv.first != cur_eq && kv.second > best_share) {
                    best_share = kv.second;
                    best_eq = kv.first;
                }
            }
            if (!best_eq.empty()) {
                rb.alt_text = equiv_to_raw[best_eq];
            }

            if (cfg.repick && !rb.frozen && rb.share < cfg.repick_tau && best_share > rb.share) {
                std::string old_text = rb.text;
                rb.text = rb.alt_text;
                rb.alt_text = old_text;
                rb.share = best_share;
            }

            if (rb.share < cfg.tau) {
                rb.uncertain = true;
            }
        }

        result.blocks.push_back(std::move(rb));
    }

    // 5. 「的/地/得」 disambiguation for `de` within last 3 syllables (not final syllable)
    if (cfg.repick && cfg.de_disambig && n_complete >= 2 && lm.is_loaded()) {
        std::vector<std::string> cur_chars;
        for (const auto& rb : result.blocks) {
            auto chs = split_utf8_chars(rb.text);
            for (auto& c : chs) cur_chars.push_back(std::move(c));
        }
        if (cur_chars.size() >= n_complete) {
            for (size_t i = (n_complete > 3 ? n_complete - 3 : 0); i + 1 < n_complete; ++i) {
                if (syllables[i].full_pinyin != "de") continue;
                // Check if this syllable belongs to a frozen block
                bool is_frozen = false;
                size_t blk_idx = 0;
                for (size_t bi = 0; bi < result.blocks.size(); ++bi) {
                    if (i >= result.blocks[bi].syl_start && i < result.blocks[bi].syl_end) {
                        is_frozen = result.blocks[bi].frozen;
                        blk_idx = bi;
                        break;
                    }
                }
                if (is_frozen || result.blocks[blk_idx].syl_end - result.blocks[blk_idx].syl_start != 1) {
                    continue;
                }
                const std::string orig = cur_chars[i];
                if (orig != "的" && orig != "地" && orig != "得") continue;

                static const char* kDe[3] = {"的", "地", "得"};
                float sc[3] = {-1e9f, -1e9f, -1e9f};
                for (int k = 0; k < 3; ++k) {
                    std::vector<int> tids;
                    tids.reserve(n_complete);
                    bool ok = true;
                    for (size_t j = 0; j < n_complete; ++j) {
                        const std::string& ch = (j == i) ? std::string(kDe[k]) : cur_chars[j];
                        int tid = lm.vocab_token_id(ch);
                        if (tid < 0) { ok = false; break; }
                        tids.push_back(tid);
                    }
                    if (ok) sc[k] = score_token_seq(lm, tids);
                }
                int best_k = (orig == "的") ? 0 : (orig == "地" ? 1 : 2);
                if (orig == "的") {
                    if (sc[1] > sc[0] || sc[2] > sc[0]) {
                        best_k = (sc[1] >= sc[2]) ? 1 : 2;
                    }
                } else {
                    if (sc[0] > sc[best_k] + 2.0f) {
                        best_k = 0;
                    } else if (sc[1] > sc[best_k] && best_k != 1) {
                        best_k = 1;
                    } else if (sc[2] > sc[best_k] && best_k != 2) {
                        best_k = 2;
                    }
                }
                if (std::string(kDe[best_k]) != orig) {
                    result.blocks[blk_idx].alt_text = orig;
                    result.blocks[blk_idx].text = kDe[best_k];
                    cur_chars[i] = kDe[best_k];
                }
            }
        }
    }

    for (const auto& rb : result.blocks) {
        result.sentence += rb.text;
    }

    result.top_sentences.push_back(result.sentence);
    for (const auto& ps : pool) {
        if (ps.text != result.sentence &&
            std::find(result.top_sentences.begin(), result.top_sentences.end(), ps.text) ==
                result.top_sentences.end()) {
            result.top_sentences.push_back(ps.text);
            if (result.top_sentences.size() >= 15) break;
        }
    }
    return result;
}

}  // namespace sunmao
