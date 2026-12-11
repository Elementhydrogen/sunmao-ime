#include "../src/core/sunmao_engine.h"

#include "test_check.h"
#include <iostream>

int main() {
    sunmao::EngineConfig cfg;
    cfg.model_dir = SUNMAO_SOURCE_DIR "/models";
    cfg.threads = 4;
    cfg.beam_width = 16;

    sunmao::SunmaoEngine engine;
    SUNMAO_CHECK(engine.init(cfg, false));
    SUNMAO_CHECK(engine.is_lm_ready());

    // 1. Whole-sentence evaluation
    auto res = engine.evaluate_pinyin("jintiantianqizhenhao");
    std::cout << "jintiantianqizhenhao -> " << res.sentence << "\n";
    SUNMAO_CHECK(res.sentence == "今天天气真好");

    // 2. Key-by-key typing + Tab + Space commit + context update
    engine.reset();
    for (char c : std::string("womingtianqubeijing")) {
        SUNMAO_CHECK(engine.handle_char(c));
    }
    auto snap = engine.snapshot();
    SUNMAO_CHECK(!snap.sentence.empty());
    SUNMAO_CHECK(engine.handle_tab(false));
    SUNMAO_CHECK(engine.snapshot().focus_block == 0);
    std::string committed = engine.handle_space();
    SUNMAO_CHECK(!committed.empty());
    SUNMAO_CHECK(!engine.has_input());

    // 3. Rich candidates & partial commit
    engine.reset();
    for (char c : std::string("jintiantianqizhenhao")) {
        SUNMAO_CHECK(engine.handle_char(c));
    }
    auto rich_snap = engine.snapshot();
    std::cout << "rich candidates count=" << rich_snap.candidates.size() << "\n";
    SUNMAO_CHECK(rich_snap.candidates.size() >= 20);

    // 4. Auto-learning: 2s anti-delete + collocation & GPT-2 joint scoring
    std::string tmp_dict = "/tmp/sunmao_test_learned.tsv";
    std::remove(tmp_dict.c_str());
    {
        sunmao::EngineConfig lcfg = cfg;
        lcfg.user_dict_path = tmp_dict;
        sunmao::SunmaoEngine e2;
        SUNMAO_CHECK(e2.init(lcfg, false));

        // 4a. 2-second anti-delete: stage commit then immediately cancel -> not learned
        e2.user_learner().stage_commit("测试", "wucuo", "无错");
        SUNMAO_CHECK(e2.user_learner().cancel_recent(2000));
        e2.user_learner().flush_all(true);
        SUNMAO_CHECK(e2.user_learner().total_entries() == 0);

        // 4b. Collocation + spelling joint scoring with GPT-2
        for (int k = 0; k < 4; ++k) {
            e2.user_learner().record_collocation("榫卯", "shurufa", "输入法");
            e2.user_learner().record("nihao", "泥嚎");
        }
        float b_with_ctx = e2.user_learner().score_bonus("榫卯", "shurufa", "输入法");
        float b_no_ctx = e2.user_learner().score_bonus("其他", "shurufa", "输入法");
        SUNMAO_CHECK(b_with_ctx > b_no_ctx);

        for (char c : std::string("nihao")) SUNMAO_CHECK(e2.handle_char(c));
        auto s = e2.snapshot();
        bool found_learned = false;
        for (const auto& c : s.candidates) {
            if (c.text == "泥嚎") {
                found_learned = true;
                break;
            }
        }
        SUNMAO_CHECK(found_learned);
    }
    std::remove(tmp_dict.c_str());

    // 5. Backspace & Escape
    engine.reset();
    engine.handle_char('n');
    engine.handle_char('i');
    SUNMAO_CHECK(engine.handle_backspace());
    SUNMAO_CHECK(engine.snapshot().raw_input == "n");
    engine.reset();
    SUNMAO_CHECK(!engine.has_input());

    std::cout << "test_engine: ALL PASSED\n";
    return 0;
}
