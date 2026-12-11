#include "../src/core/gpt2_tree_lm.h"

#include "test_check.h"
#include <cmath>
#include <iostream>

int main() {
    sunmao::Gpt2TreeLM lm;
    bool ok = lm.load(SUNMAO_SOURCE_DIR "/models/gpt2.gguf", 4, 256);
    SUNMAO_CHECK(ok && lm.is_loaded());
    SUNMAO_CHECK(lm.vocab_size() == 21128);
    SUNMAO_CHECK(lm.n_layer() == 12);
    SUNMAO_CHECK(lm.d_model() == 768);

    int t_jin = lm.vocab_token_id("今");
    int t_tian = lm.vocab_token_id("天");
    int t_qi = lm.vocab_token_id("气");
    int t_zhen = lm.vocab_token_id("真");
    int t_hao = lm.vocab_token_id("好");
    int t_zhuo = lm.vocab_token_id("桌");
    SUNMAO_CHECK(t_jin >= 0 && t_tian >= 0 && t_qi >= 0 && t_zhen >= 0 && t_hao >= 0 && t_zhuo >= 0);

    // 1. Sequential context evaluation
    lm.set_context("今天天气真");
    int r1 = lm.context_root();
    float lp_hao_seq = lm.log_prob(r1, t_hao);
    float lp_zhuo_seq = lm.log_prob(r1, t_zhuo);
    SUNMAO_CHECK(std::isfinite(lp_hao_seq) && std::isfinite(lp_zhuo_seq));
    SUNMAO_CHECK(lp_hao_seq > lp_zhuo_seq);

    // 2. Prefix-tree branching evaluation must match sequential evaluation within 1e-3
    lm.set_context("今天");
    int root = lm.context_root();
    int n_tian = lm.add_node(root, t_tian);
    int n_qi = lm.add_node(n_tian, t_qi);
    int n_zhen = lm.add_node(n_qi, t_zhen);
    int n_other = lm.add_node(root, t_zhuo);  // unrelated sibling branch in same flush
    SUNMAO_CHECK(n_other >= 0);
    lm.flush();

    float lp_hao_tree = lm.log_prob(n_zhen, t_hao);
    float lp_zhuo_tree = lm.log_prob(n_zhen, t_zhuo);
    std::cout << "seq=" << lp_hao_seq << ", tree=" << lp_hao_tree
              << ", diff=" << std::fabs(lp_hao_seq - lp_hao_tree) << "\n";
    SUNMAO_CHECK(std::fabs(lp_hao_seq - lp_hao_tree) < 1e-3f);
    SUNMAO_CHECK(std::fabs(lp_zhuo_seq - lp_zhuo_tree) < 1e-3f);

    std::cout << "test_gpt2_lm: ALL PASSED\n";
    return 0;
}
