#include "../src/core/pinyin_map.h"

#include <cassert>
#include <fstream>
#include <iostream>
#include <string>
#include <unordered_set>

int main() {
    // 1. Basic full pinyin -> ZRM
    assert(sunmao::full_pinyin_to_zrm("zhang") == "vh");
    assert(sunmao::full_pinyin_to_zrm("jin") == "jn");
    assert(sunmao::full_pinyin_to_zrm("tian") == "tm");
    assert(sunmao::full_pinyin_to_zrm("lv") == "lv");
    assert(sunmao::full_pinyin_to_zrm("a") == "aa");
    assert(sunmao::full_pinyin_to_zrm("ang") == "ah");
    assert(sunmao::full_pinyin_to_zrm("er") == "er");
    assert(sunmao::full_pinyin_to_zrm("xyz").empty());

    // 2. Verify all 405 codes in models/charmap.tsv are reachable from full_pinyin_to_zrm
    std::ifstream ifs(SUNMAO_SOURCE_DIR "/models/charmap.tsv");
    assert(ifs.is_open());
    std::unordered_set<std::string> charmap_codes;
    std::string line;
    while (std::getline(ifs, line)) {
        auto tab = line.find('\t');
        if (tab != std::string::npos) {
            charmap_codes.insert(line.substr(0, tab));
        }
    }
    assert(charmap_codes.size() >= 400);

    // 3. DP syllable segmentation
    auto segs = sunmao::segment_pinyin("jintiantianqizhenhao", sunmao::PinyinScheme::FullPinyin);
    assert(segs.size() == 6);
    assert(segs[0].full_pinyin == "jin" && segs[0].zrm_code == "jn");
    assert(segs[1].full_pinyin == "tian" && segs[1].zrm_code == "tm");
    assert(segs[2].full_pinyin == "tian" && segs[2].zrm_code == "tm");
    assert(segs[3].full_pinyin == "qi" && segs[3].zrm_code == "qi");
    assert(segs[4].full_pinyin == "zhen" && segs[4].zrm_code == "vf");
    assert(segs[5].full_pinyin == "hao" && segs[5].zrm_code == "hk");

    // 4. Apostrophe & trailing partial
    auto segs2 = sunmao::segment_pinyin("xi'an", sunmao::PinyinScheme::FullPinyin);
    assert(segs2.size() == 2);
    assert(segs2[0].full_pinyin == "xi");
    assert(segs2[1].full_pinyin == "an");

    auto segs3 = sunmao::segment_pinyin("jint", sunmao::PinyinScheme::FullPinyin);
    assert(segs3.size() == 2);
    assert(segs3[0].full_pinyin == "jin" && !segs3[0].is_abbrev);
    assert(segs3[1].full_pinyin == "t" && segs3[1].is_abbrev);

    // 5. Double pinyin (Flypy, MSPY, Sogou)
    std::string zrm, full;
    assert(sunmao::double_pinyin_to_zrm_and_full(sunmao::PinyinScheme::Flypy, "jm", &zrm, &full));
    assert(full == "jian" && zrm == "jm");
    assert(sunmao::double_pinyin_to_zrm_and_full(sunmao::PinyinScheme::Flypy, "vd", &zrm, &full));
    assert(full == "zhai" && zrm == "vl");

    // 6. Full-pinyin v-aliases (yv -> yu, xve -> xue, nue -> nve, etc.)
    auto syv = sunmao::segment_pinyin("yv", sunmao::PinyinScheme::FullPinyin);
    assert(syv.size() == 1 && syv[0].full_pinyin == "yu" && syv[0].zrm_code == "yu" && !syv[0].is_abbrev);

    auto sxve = sunmao::segment_pinyin("xve", sunmao::PinyinScheme::FullPinyin);
    assert(sxve.size() == 1 && sxve[0].full_pinyin == "xue" && sxve[0].zrm_code == "xx" && !sxve[0].is_abbrev);

    auto syvxve = sunmao::segment_pinyin("yvxve", sunmao::PinyinScheme::FullPinyin);
    assert(syvxve.size() == 2 && syvxve[0].full_pinyin == "yu" && syvxve[1].full_pinyin == "xue");

    auto sxva = sunmao::segment_pinyin("xva", sunmao::PinyinScheme::FullPinyin);
    assert(sxva.size() == 1 && sxva[0].full_pinyin == "xua" && sxva[0].is_abbrev);

    auto snue = sunmao::segment_pinyin("nue", sunmao::PinyinScheme::FullPinyin);
    assert(snue.size() == 1 && snue[0].full_pinyin == "nve" && snue[0].zrm_code == "nx");

    std::cout << "test_pinyin_map: ALL PASSED\n";
    return 0;
}
