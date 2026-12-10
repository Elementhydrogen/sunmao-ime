#include "ime_decoder.h"

#ifdef SUNMAO_USE_LIBIME
#include <libime/core/userlanguagemodel.h>
#include <libime/pinyin/pinyincontext.h>
#include <libime/pinyin/pinyindictionary.h>
#include <libime/pinyin/pinyinime.h>
#endif

#include <filesystem>
#include <unordered_set>

namespace sunmao {

#ifdef SUNMAO_USE_LIBIME
namespace {

size_t utf8_char_count(const std::string& s) {
    size_t cnt = 0;
    for (unsigned char c : s) {
        if ((c & 0xC0) != 0x80) ++cnt;
    }
    return cnt;
}

std::string find_existing_file(const std::string& preferred,
                               const std::vector<std::string>& fallbacks) {
    if (!preferred.empty() && std::filesystem::exists(preferred)) {
        return preferred;
    }
    for (const auto& p : fallbacks) {
        if (std::filesystem::exists(p)) return p;
    }
    return "";
}

}  // namespace
#endif

ImeDecoder::ImeDecoder() = default;
ImeDecoder::~ImeDecoder() = default;

bool ImeDecoder::load(const std::string& dict_path, const std::string& lm_path) {
#ifdef SUNMAO_USE_LIBIME
    std::string dpath = find_existing_file(dict_path, {
        "/usr/share/libime/sc.dict",
        "/usr/local/share/libime/sc.dict",
    });
    std::string lpath = find_existing_file(lm_path, {
        "/usr/lib/x86_64-linux-gnu/libime/zh_CN.lm",
        "/usr/lib/aarch64-linux-gnu/libime/zh_CN.lm",
        "/usr/lib/libime/zh_CN.lm",
        "/usr/share/libime/zh_CN.lm",
    });

    if (dpath.empty() || lpath.empty()) return false;

    try {
        auto dict = std::make_unique<libime::PinyinDictionary>();
        dict->load(libime::PinyinDictionary::SystemDict, dpath.c_str(),
                   libime::PinyinDictFormat::Binary);
        auto model = std::make_unique<libime::UserLanguageModel>(lpath.c_str());

        ime_ = std::make_unique<libime::PinyinIME>(std::move(dict), std::move(model));
        ime_->setNBest(5);
        ime_->setBeamSize(16);
        ime_->setFrameSize(16);
        ime_->setFuzzyFlags(libime::PinyinFuzzyFlag::None);
        return true;
    } catch (...) {
        ime_.reset();
        return false;
    }
#else
    (void)dict_path;
    (void)lm_path;
    return true;
#endif
}

std::vector<DecodedSentence> ImeDecoder::decode(const std::string& full_pinyin, size_t top_k) const {
    std::vector<DecodedSentence> results;
#ifdef SUNMAO_USE_LIBIME
    if (!ime_ || full_pinyin.empty()) return results;

    ime_->setNBest(std::max<size_t>(top_k, 5));
    libime::PinyinContext ctx(ime_.get());
    ctx.type(full_pinyin);

    const auto& cands = ctx.candidates();
    std::unordered_set<std::string> seen;

    for (const auto& cand : cands) {
        std::string text = cand.toString();
        if (text.empty() || seen.count(text)) continue;
        seen.insert(text);

        DecodedSentence ds;
        ds.text = text;
        ds.libime_score = cand.score();

        size_t syl_cursor = 0;
        for (const auto* node : cand.sentence()) {
            const std::string& w = node->word();
            if (w.empty()) continue;
            size_t nchars = utf8_char_count(w);
            ds.blocks.push_back({w, syl_cursor, syl_cursor + nchars});
            syl_cursor += nchars;
        }
        if (!ds.blocks.empty()) {
            results.push_back(std::move(ds));
            if (results.size() >= top_k) break;
        }
    }
#else
    (void)full_pinyin;
    (void)top_k;
#endif
    return results;
}

std::vector<std::string> ImeDecoder::decode_word(const std::string& full_pinyin, size_t max_cands) const {
    std::vector<std::string> out;
#ifdef SUNMAO_USE_LIBIME
    if (!ime_ || full_pinyin.empty()) return out;

    ime_->setNBest(std::max<size_t>(max_cands, 8));
    libime::PinyinContext ctx(ime_.get());
    ctx.type(full_pinyin);

    std::unordered_set<std::string> seen;
    for (const auto& cand : ctx.candidates()) {
        std::string s = cand.toString();
        if (!s.empty() && !seen.count(s)) {
            seen.insert(s);
            out.push_back(std::move(s));
            if (out.size() >= max_cands) break;
        }
    }
#else
    (void)full_pinyin;
    (void)max_cands;
#endif
    return out;
}

}  // namespace sunmao
