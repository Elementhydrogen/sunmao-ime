#include "../src/core/english_lm.h"

#include <algorithm>
#include "test_check.h"
#include <iostream>
#include <string>
#include <vector>

static bool contains_word(const std::vector<sunmao::EnglishCandidate>& cands, const std::string& w) {
    for (const auto& c : cands) {
        if (c.word == w) return true;
    }
    return false;
}

int main() {
    sunmao::EnglishLM elm;
    bool ok = elm.load(SUNMAO_SOURCE_DIR "/models/gpt2-en.gguf", 4, 256);
    SUNMAO_CHECK(ok && elm.is_loaded());

    // 1. Next-word prediction: "Thank" -> "you"
    elm.set_context("Thank");
    auto nxt1 = elm.predict_next(5);
    SUNMAO_CHECK(!nxt1.empty());
    std::cout << "Next after 'Thank':";
    for (const auto& c : nxt1) std::cout << " " << c.word;
    std::cout << "\n";
    SUNMAO_CHECK(contains_word(nxt1, "you"));

    // 2. Next-word prediction: "How are" -> "you"
    elm.set_context("How are");
    auto nxt2 = elm.predict_next(5);
    std::cout << "Next after 'How are':";
    for (const auto& c : nxt2) std::cout << " " << c.word;
    std::cout << "\n";
    SUNMAO_CHECK(contains_word(nxt2, "you"));

    // 3. Context-aware prefix completion: "machine " + "lear" -> "learning"
    elm.set_context("machine");
    auto comp1 = elm.complete_prefix("lear", 5);
    std::cout << "Complete 'machine ' + 'lear':";
    for (const auto& c : comp1) std::cout << " " << c.word;
    std::cout << "\n";
    SUNMAO_CHECK(contains_word(comp1, "learning"));

    // 4. Context-aware prefix completion: "artificial " + "intel" -> "intelligence"
    elm.set_context("artificial");
    auto comp2 = elm.complete_prefix("intel", 5);
    std::cout << "Complete 'artificial ' + 'intel':";
    for (const auto& c : comp2) std::cout << " " << c.word;
    std::cout << "\n";
    SUNMAO_CHECK(contains_word(comp2, "intelligence"));

    // 5. Typo correction: "teh" -> "the"
    elm.set_context("in");
    auto typo = elm.complete_prefix("teh", 5);
    std::cout << "Typo 'in ' + 'teh':";
    for (const auto& c : typo) std::cout << " " << c.word;
    std::cout << "\n";
    SUNMAO_CHECK(contains_word(typo, "the"));

    std::cout << "test_english_lm: ALL PASSED\n";
    return 0;
}
