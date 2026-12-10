#pragma once

#include <chrono>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace sunmao {

struct LearnedEntry {
    std::string text;
    uint32_t count = 1;
    int64_t last_ts = 0;
};

struct BlockLearnPiece {
    std::string pinyin;
    std::string text;
};

// Persistent model-integrated learner for:
// 1. Frequent spellings (pinyin -> text)
// 2. Context collocations (prev_ctx + pinyin -> text, and intra-sentence word pairs)
// Includes a 2-second pending buffer so mistakes deleted via Backspace are never learned.
class UserLearner {
public:
    UserLearner() = default;

    bool load(const std::string& path);
    bool save() const;

    // Stages a commit into the 2-second pending buffer (not learned until flush_ready).
    void stage_commit(const std::string& prev_ctx,
                      const std::string& pinyin_key,
                      const std::string& text,
                      const std::vector<BlockLearnPiece>& blocks = {});

    // Cancels the most recent pending commit if made within `window_ms` (e.g. 2000 ms).
    bool cancel_recent(int window_ms = 2000);

    // Commits all pending items older than `delay_ms` and persists if any were flushed.
    void flush_ready(int delay_ms = 2000);

    // Flushes pending items (if `force == true`, flushes regardless of age; else only >= 2000ms).
    void flush_all(bool force = false);

    // Direct immediate record (useful for tests).
    void record(const std::string& pinyin_key, const std::string& text);
    void record_collocation(const std::string& prev_ctx,
                            const std::string& pinyin_key,
                            const std::string& text);

    // Log-probability bonus (in nats) for GPT-2 joint scoring.
    float score_bonus(const std::string& prev_ctx,
                      const std::string& pinyin_key,
                      const std::string& text) const;

    // Context-aware lookup combining collocations and spellings, sorted by score_bonus desc.
    std::vector<LearnedEntry> lookup_contextual(const std::string& prev_ctx,
                                                const std::string& pinyin_key,
                                                size_t max_results = 6) const;

    // Legacy spelling-only lookup.
    std::vector<LearnedEntry> lookup(const std::string& pinyin_key, size_t max_results = 6) const;

    void clear();
    size_t total_entries() const;
    size_t pending_count() const { return pending_.size(); }
    const std::string& path() const { return path_; }

private:
    struct PendingCommit {
        std::string prev_ctx;
        std::string pinyin_key;
        std::string text;
        std::vector<BlockLearnPiece> blocks;
        std::chrono::steady_clock::time_point committed_at;
    };

    void commit_pending_item(const PendingCommit& item);
    void record_spelling_internal(const std::string& key, const std::string& text, int64_t ts);
    void record_colloc_internal(const std::string& ctx_suffix,
                                const std::string& key,
                                const std::string& text,
                                int64_t ts);
    void prune_if_needed();

    std::string path_;
    std::unordered_map<std::string, std::vector<LearnedEntry>> spellings_;
    std::unordered_map<std::string, std::vector<LearnedEntry>> collocations_;
    std::vector<PendingCommit> pending_;
};

}  // namespace sunmao
