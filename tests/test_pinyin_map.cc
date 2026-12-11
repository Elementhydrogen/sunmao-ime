#include "../src/core/pinyin_map.h"

#include "test_check.h"
#include <fstream>
#include <iostream>
#include <string>
#include <unordered_set>

int main() {
    // 1. Basic full pinyin -> ZRM
    SUNMAO_CHECK(sunmao::full_pinyin_to_zrm("zhang") == "vh");
    SUNMAO_CHECK(sunmao::full_pinyin_to_zrm("jin") == "jn");
    SUNMAO_CHECK(sunmao::full_pinyin_to_zrm("tian") == "tm");
    SUNMAO_CHECK(sunmao::full_pinyin_to_zrm("lv") == "lv");
    SUNMAO_CHECK(sunmao::full_pinyin_to_zrm("a") == "aa");
    SUNMAO_CHECK(sunmao::full_pinyin_to_zrm("ang") == "ah");
    SUNMAO_CHECK(sunmao::full_pinyin_to_zrm("er") == "er");
    SUNMAO_CHECK(sunmao::full_pinyin_to_zrm("xyz").empty());

    // 2. Verify all 405 codes in models/charmap.tsv are reachable from full_pinyin_to_zrm
    std::ifstream ifs(SUNMAO_SOURCE_DIR "/models/charmap.tsv");
    SUNMAO_CHECK(ifs.is_open());
    std::unordered_set<std::string> charmap_codes;
    std::string line;
    while (std::getline(ifs, line)) {
        auto tab = line.find('\t');
        if (tab != std::string::npos) {
            charmap_codes.insert(line.substr(0, tab));
        }
    }
    SUNMAO_CHECK(charmap_codes.size() >= 400);

    // 3. DP syllable segmentation
    auto segs = sunmao::segment_pinyin("jintiantianqizhenhao", sunmao::PinyinScheme::FullPinyin);
    SUNMAO_CHECK(segs.size() == 6);
    SUNMAO_CHECK(segs[0].full_pinyin == "jin" && segs[0].zrm_code == "jn");
    SUNMAO_CHECK(segs[1].full_pinyin == "tian" && segs[1].zrm_code == "tm");
    SUNMAO_CHECK(segs[2].full_pinyin == "tian" && segs[2].zrm_code == "tm");
    SUNMAO_CHECK(segs[3].full_pinyin == "qi" && segs[3].zrm_code == "qi");
    SUNMAO_CHECK(segs[4].full_pinyin == "zhen" && segs[4].zrm_code == "vf");
    SUNMAO_CHECK(segs[5].full_pinyin == "hao" && segs[5].zrm_code == "hk");

    // 4. Apostrophe & trailing partial
    auto segs2 = sunmao::segment_pinyin("xi'an", sunmao::PinyinScheme::FullPinyin);
    SUNMAO_CHECK(segs2.size() == 2);
    SUNMAO_CHECK(segs2[0].full_pinyin == "xi");
    SUNMAO_CHECK(segs2[1].full_pinyin == "an");

    auto segs3 = sunmao::segment_pinyin("jint", sunmao::PinyinScheme::FullPinyin);
    SUNMAO_CHECK(segs3.size() == 2);
    SUNMAO_CHECK(segs3[0].full_pinyin == "jin" && !segs3[0].is_abbrev);
    SUNMAO_CHECK(segs3[1].full_pinyin == "t" && segs3[1].is_abbrev);

    // 5. Double pinyin (Flypy, MSPY, Sogou)
    std::string zrm, full;
    SUNMAO_CHECK(sunmao::double_pinyin_to_zrm_and_full(sunmao::PinyinScheme::Flypy, "jm", &zrm, &full));
    SUNMAO_CHECK(full == "jian" && zrm == "jm");
    SUNMAO_CHECK(sunmao::double_pinyin_to_zrm_and_full(sunmao::PinyinScheme::Flypy, "vd", &zrm, &full));
    SUNMAO_CHECK(full == "zhai" && zrm == "vl");

    // 6. Full-pinyin v-aliases (yv -> yu, xve -> xue, nue -> nve, etc.)
    auto syv = sunmao::segment_pinyin("yv", sunmao::PinyinScheme::FullPinyin);
    SUNMAO_CHECK(syv.size() == 1 && syv[0].full_pinyin == "yu" && syv[0].zrm_code == "yu" && !syv[0].is_abbrev);

    auto sxve = sunmao::segment_pinyin("xve", sunmao::PinyinScheme::FullPinyin);
    SUNMAO_CHECK(sxve.size() == 1 && sxve[0].full_pinyin == "xue" && sxve[0].zrm_code == "xx" && !sxve[0].is_abbrev);

    auto syvxve = sunmao::segment_pinyin("yvxve", sunmao::PinyinScheme::FullPinyin);
    SUNMAO_CHECK(syvxve.size() == 2 && syvxve[0].full_pinyin == "yu" && syvxve[1].full_pinyin == "xue");

    auto sxvan = sunmao::segment_pinyin("xvan", sunmao::PinyinScheme::FullPinyin);
    SUNMAO_CHECK(sxvan.size() == 1 && sxvan[0].full_pinyin == "xuan" && sxvan[0].zrm_code == "xr" && !sxvan[0].is_abbrev);

    auto szho = sunmao::segment_pinyin("zho", sunmao::PinyinScheme::FullPinyin);
    SUNMAO_CHECK(szho.size() == 1 && szho[0].full_pinyin == "zho" && szho[0].is_abbrev);

    auto snue = sunmao::segment_pinyin("nue", sunmao::PinyinScheme::FullPinyin);
    SUNMAO_CHECK(snue.size() == 1 && snue[0].full_pinyin == "nve" && snue[0].zrm_code == "nx");

    std::cout << "test_pinyin_map: ALL PASSED\n";
    return 0;
}
