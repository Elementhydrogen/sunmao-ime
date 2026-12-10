#include "user_learner.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace sunmao {

namespace {

constexpr size_t kMaxTotalEntries = 5000;
constexpr size_t kMaxUtf8Chars = 24;

int64_t now_epoch() {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

std::string normalize_key(const std::string& raw) {
    std::string k;
    k.reserve(raw.size());
    for (unsigned char c : raw) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) {
            k.push_back(static_cast<char>(std::tolower(c)));
        }
    }
    return k;
}

std::vector<std::string> split_utf8(const std::string& s) {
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

bool is_valid_chinese_text(const std::string& text) {
    if (text.empty()) return false;
    bool has_non_ascii = false;
    for (unsigned char c : text) {
        if (c >= 0x80) {
            has_non_ascii = true;
            break;
        }
    }
    if (!has_non_ascii) return false;
    auto chars = split_utf8(text);
    return !chars.empty() && chars.size() <= kMaxUtf8Chars;
}

std::string utf8_suffix(const std::string& text, size_t max_chars) {
    auto chars = split_utf8(text);
    if (chars.empty()) return "";
    size_t start = chars.size() > max_chars ? (chars.size() - max_chars) : 0;
    std::string out;
    for (size_t i = start; i < chars.size(); ++i) out += chars[i];
    return out;
}

}  // namespace

bool UserLearner::load(const std::string& path) {
    path_ = path;
    spellings_.clear();
    collocations_.clear();
    pending_.clear();
    if (path_.empty() || !std::filesystem::exists(path_)) return false;

    std::ifstream ifs(path_);
    if (!ifs.is_open()) return false;

    std::string line;
    while (std::getline(ifs, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::vector<std::string> cols;
        std::istringstream iss(line);
        std::string tok;
        while (std::getline(iss, tok, '\t')) cols.push_back(tok);

        try {
            if (cols.size() >= 5 && cols[0] == "S") {
                uint32_t cnt = static_cast<uint32_t>(std::stoul(cols[3]));
                int64_t ts = std::stoll(cols[4]);
                spellings_[cols[1]].push_back({cols[2], cnt, ts});
            } else if (cols.size() >= 6 && cols[0] == "C") {
                uint32_t cnt = static_cast<uint32_t>(std::stoul(cols[4]));
                int64_t ts = std::stoll(cols[5]);
                collocations_[cols[1] + "\t" + cols[2]].push_back({cols[3], cnt, ts});
            } else if (cols.size() >= 3 && cols[0] != "S" && cols[0] != "C") {
                // Backward-compatible 4-column spelling format
                uint32_t cnt = static_cast<uint32_t>(std::stoul(cols[2]));
                int64_t ts = cols.size() >= 4 ? std::stoll(cols[3]) : 0;
                spellings_[cols[0]].push_back({cols[1], cnt, ts});
            }
        } catch (...) {
            continue;
        }
    }
    return true;
}

bool UserLearner::save() const {
    if (path_.empty()) return false;
    std::filesystem::path p(path_);
    if (p.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(p.parent_path(), ec);
    }

    std::string tmp = path_ + ".tmp";
    std::ofstream ofs(tmp, std::ios::trunc);
    if (!ofs.is_open()) return false;

    for (const auto& kv : spellings_) {
        for (const auto& e : kv.second) {
            ofs << "S\t" << kv.first << '\t' << e.text << '\t' << e.count << '\t' << e.last_ts << '\n';
        }
    }
    for (const auto& kv : collocations_) {
        for (const auto& e : kv.second) {
            ofs << "C\t" << kv.first << '\t' << e.text << '\t' << e.count << '\t' << e.last_ts << '\n';
        }
    }
    ofs.close();
    std::error_code ec;
    std::filesystem::rename(tmp, path_, ec);
    return !ec;
}

void UserLearner::stage_commit(const std::string& prev_ctx,
                               const std::string& pinyin_key,
                               const std::string& text,
                               const std::vector<BlockLearnPiece>& blocks) {
    std::string key = normalize_key(pinyin_key);
    if (key.empty() || !is_valid_chinese_text(text)) return;
    pending_.push_back({utf8_suffix(prev_ctx, 2), key, text, blocks, std::chrono::steady_clock::now()});
}

bool UserLearner::cancel_recent(int window_ms) {
    if (pending_.empty()) return false;
    auto now = std::chrono::steady_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                       now - pending_.back().committed_at)
                       .count();
    if (elapsed <= window_ms) {
        pending_.pop_back();
        return true;
    }
    return false;
}

void UserLearner::flush_ready(int delay_ms) {
    if (pending_.empty()) return;
    auto now = std::chrono::steady_clock::now();
    bool changed = false;
    auto it = pending_.begin();
    while (it != pending_.end()) {
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - it->committed_at).count();
        if (elapsed >= delay_ms) {
            commit_pending_item(*it);
            it = pending_.erase(it);
            changed = true;
        } else {
            ++it;
        }
    }
    if (changed) {
        prune_if_needed();
        save();
    }
}

void UserLearner::flush_all(bool force) {
    if (!force) {
        flush_ready(2000);
        return;
    }
    if (pending_.empty()) return;
    for (const auto& item : pending_) {
        commit_pending_item(item);
    }
    pending_.clear();
    prune_if_needed();
    save();
}

void UserLearner::commit_pending_item(const PendingCommit& item) {
    int64_t ts = now_epoch();
    record_spelling_internal(item.pinyin_key, item.text, ts);

    if (!item.prev_ctx.empty()) {
        record_colloc_internal(utf8_suffix(item.prev_ctx, 2), item.pinyin_key, item.text, ts);
        std::string c1 = utf8_suffix(item.prev_ctx, 1);
        if (c1 != item.prev_ctx) {
            record_colloc_internal(c1, item.pinyin_key, item.text, ts);
        }
    }

    // Also learn intra-sentence block spellings and consecutive block collocations
    for (size_t i = 0; i < item.blocks.size(); ++i) {
        std::string bk = normalize_key(item.blocks[i].pinyin);
        const std::string& bt = item.blocks[i].text;
        if (bk.empty() || !is_valid_chinese_text(bt)) continue;
        record_spelling_internal(bk, bt, ts);
        if (i > 0) {
            std::string prev_b = utf8_suffix(item.blocks[i - 1].text, 2);
            if (!prev_b.empty()) {
                record_colloc_internal(prev_b, bk, bt, ts);
            }
        }
    }
}

void UserLearner::record_spelling_internal(const std::string& key, const std::string& text, int64_t ts) {
    auto& vec = spellings_[key];
    for (auto& e : vec) {
        if (e.text == text) {
            ++e.count;
            e.last_ts = ts;
            return;
        }
    }
    vec.push_back({text, 1, ts});
    if (vec.size() > 16) {
        std::sort(vec.begin(), vec.end(), [](const LearnedEntry& a, const LearnedEntry& b) {
            if (a.count != b.count) return a.count > b.count;
            return a.last_ts > b.last_ts;
        });
        vec.resize(16);
    }
}

void UserLearner::record_colloc_internal(const std::string& ctx_suffix,
                                         const std::string& key,
                                         const std::string& text,
                                         int64_t ts) {
    if (ctx_suffix.empty() || key.empty()) return;
    std::string ckey = ctx_suffix + "\t" + key;
    auto& vec = collocations_[ckey];
    for (auto& e : vec) {
        if (e.text == text) {
            ++e.count;
            e.last_ts = ts;
            return;
        }
    }
    vec.push_back({text, 1, ts});
    if (vec.size() > 12) {
        std::sort(vec.begin(), vec.end(), [](const LearnedEntry& a, const LearnedEntry& b) {
            if (a.count != b.count) return a.count > b.count;
            return a.last_ts > b.last_ts;
        });
        vec.resize(12);
    }
}

void UserLearner::record(const std::string& pinyin_key, const std::string& text) {
    std::string key = normalize_key(pinyin_key);
    if (key.empty() || !is_valid_chinese_text(text)) return;
    record_spelling_internal(key, text, now_epoch());
    prune_if_needed();
    save();
}

void UserLearner::record_collocation(const std::string& prev_ctx,
                                     const std::string& pinyin_key,
                                     const std::string& text) {
    std::string key = normalize_key(pinyin_key);
    std::string ctx2 = utf8_suffix(prev_ctx, 2);
    if (key.empty() || ctx2.empty() || !is_valid_chinese_text(text)) return;
    record_colloc_internal(ctx2, key, text, now_epoch());
    prune_if_needed();
    save();
}

float UserLearner::score_bonus(const std::string& prev_ctx,
                               const std::string& pinyin_key,
                               const std::string& text) const {
    std::string key = normalize_key(pinyin_key);
    if (key.empty() || text.empty()) return 0.0f;

    float bonus = 0.0f;
    if (auto it = spellings_.find(key); it != spellings_.end()) {
        for (const auto& e : it->second) {
            if (e.text == text) {
                bonus += std::min(3.5f, 0.9f * std::log1p(static_cast<float>(e.count)));
                break;
            }
        }
    }

    if (!prev_ctx.empty()) {
        uint32_t best_colloc = 0;
        for (size_t len : {size_t{2}, size_t{1}}) {
            std::string suf = utf8_suffix(prev_ctx, len);
            if (suf.empty()) continue;
            auto it = collocations_.find(suf + "\t" + key);
            if (it != collocations_.end()) {
                for (const auto& e : it->second) {
                    if (e.text == text) {
                        best_colloc = std::max(best_colloc, e.count);
                        break;
                    }
                }
            }
        }
        if (best_colloc > 0) {
            bonus += std::min(4.5f, 1.8f * std::log1p(static_cast<float>(best_colloc)));
        }
    }
    return bonus;
}

std::vector<LearnedEntry> UserLearner::lookup_contextual(const std::string& prev_ctx,
                                                         const std::string& pinyin_key,
                                                         size_t max_results) const {
    std::string key = normalize_key(pinyin_key);
    if (key.empty()) return {};

    std::unordered_map<std::string, LearnedEntry> merged;
    auto merge_from = [&](const std::vector<LearnedEntry>& vec) {
        for (const auto& e : vec) {
            auto it = merged.find(e.text);
            if (it == merged.end()) {
                merged[e.text] = e;
            } else {
                it->second.count = std::max(it->second.count, e.count);
                it->second.last_ts = std::max(it->second.last_ts, e.last_ts);
            }
        }
    };

    for (size_t len : {size_t{2}, size_t{1}}) {
        std::string suf = utf8_suffix(prev_ctx, len);
        if (!suf.empty()) {
            if (auto it = collocations_.find(suf + "\t" + key); it != collocations_.end()) {
                merge_from(it->second);
            }
        }
    }
    if (auto it = spellings_.find(key); it != spellings_.end()) {
        merge_from(it->second);
    }

    std::vector<LearnedEntry> out;
    out.reserve(merged.size());
    for (auto& kv : merged) out.push_back(std::move(kv.second));

    std::sort(out.begin(), out.end(), [&](const LearnedEntry& a, const LearnedEntry& b) {
        float ba = score_bonus(prev_ctx, key, a.text);
        float bb = score_bonus(prev_ctx, key, b.text);
        if (std::fabs(ba - bb) > 1e-4f) return ba > bb;
        return a.last_ts > b.last_ts;
    });
    if (out.size() > max_results) out.resize(max_results);
    return out;
}

std::vector<LearnedEntry> UserLearner::lookup(const std::string& pinyin_key, size_t max_results) const {
    return lookup_contextual("", pinyin_key, max_results);
}

void UserLearner::prune_if_needed() {
    if (total_entries() <= kMaxTotalEntries) return;
    auto prune_map = [](std::unordered_map<std::string, std::vector<LearnedEntry>>& mp) {
        for (auto it = mp.begin(); it != mp.end();) {
            auto& v = it->second;
            v.erase(std::remove_if(v.begin(), v.end(),
                                   [](const LearnedEntry& e) { return e.count <= 1; }),
                    v.end());
            if (v.empty()) it = mp.erase(it);
            else ++it;
        }
    };
    prune_map(spellings_);
    prune_map(collocations_);
}

void UserLearner::clear() {
    spellings_.clear();
    collocations_.clear();
    pending_.clear();
    save();
}

size_t UserLearner::total_entries() const {
    size_t n = 0;
    for (const auto& kv : spellings_) n += kv.second.size();
    for (const auto& kv : collocations_) n += kv.second.size();
    return n;
}

}  // namespace sunmao
