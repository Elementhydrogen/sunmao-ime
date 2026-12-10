#include "pinyin_map.h"

#include <algorithm>
#include <cctype>
#include <limits>
#include <unordered_map>
#include <unordered_set>

namespace sunmao {
namespace {

// Ziranma (自然码) double-pinyin mapping:
// Initials: zh->v, ch->i, sh->u, zero-initial handled specially.
// Finals:
//   iu->q, ia/ua->w, e->e, uan/er->r, uai/ing->y, sh/u->u, ch/i->i, o/uo->o, un->p,
//   a->a, ong/iong->s, iang/uang->d, en->f, eng->g, ang->h, an->j, ao->k, ai->l,
//   ei->z, ie->x, iao->c, zh/v/ui->v, ou->b, in->n, ian->m
// Zero-initial rules in Ziranma:
//   1-letter final (a, e, o): aa, ee, oo
//   2-letter final (ai, an, ao, ei, en, er, ou): as-is (ai, an, ao, ei, en, er, ou)
//   3-letter final (ang): ah (a + h)

struct SyllableEntry {
    const char* full;
    const char* zrm;
};

static const SyllableEntry kSyllables[] = {
    {"a", "aa"}, {"ai", "ai"}, {"an", "an"}, {"ang", "ah"}, {"ao", "ao"},
    {"ba", "ba"}, {"bai", "bl"}, {"ban", "bj"}, {"bang", "bh"}, {"bao", "bk"},
    {"bei", "bz"}, {"ben", "bf"}, {"beng", "bg"}, {"bi", "bi"}, {"bian", "bm"},
    {"biao", "bc"}, {"bie", "bx"}, {"bin", "bn"}, {"bing", "by"}, {"bo", "bo"},
    {"bu", "bu"},
    {"ca", "ca"}, {"cai", "cl"}, {"can", "cj"}, {"cang", "ch"}, {"cao", "ck"},
    {"ce", "ce"}, {"cen", "cf"}, {"ceng", "cg"},
    {"cha", "ia"}, {"chai", "il"}, {"chan", "ij"}, {"chang", "ih"}, {"chao", "ik"},
    {"che", "ie"}, {"chen", "if"}, {"cheng", "ig"}, {"chi", "ii"}, {"chong", "is"},
    {"chou", "ib"}, {"chu", "iu"}, {"chua", "iw"}, {"chuai", "iy"}, {"chuan", "ir"},
    {"chuang", "id"}, {"chui", "iv"}, {"chun", "ip"}, {"chuo", "io"},
    {"ci", "ci"}, {"cong", "cs"}, {"cou", "cb"}, {"cu", "cu"}, {"cuan", "cr"},
    {"cui", "cv"}, {"cun", "cp"}, {"cuo", "co"},
    {"da", "da"}, {"dai", "dl"}, {"dan", "dj"}, {"dang", "dh"}, {"dao", "dk"},
    {"de", "de"}, {"dei", "dz"}, {"den", "df"}, {"deng", "dg"}, {"di", "di"},
    {"dia", "dw"}, {"dian", "dm"}, {"diao", "dc"}, {"die", "dx"}, {"ding", "dy"},
    {"diu", "dq"}, {"dong", "ds"}, {"dou", "db"}, {"du", "du"}, {"duan", "dr"},
    {"dui", "dv"}, {"dun", "dp"}, {"duo", "do"},
    {"e", "ee"}, {"ei", "ei"}, {"en", "en"}, {"eng", "eg"}, {"er", "er"},
    {"fa", "fa"}, {"fan", "fj"}, {"fang", "fh"}, {"fei", "fz"}, {"fen", "ff"},
    {"feng", "fg"}, {"fiao", "fc"}, {"fo", "fo"}, {"fou", "fb"}, {"fu", "fu"},
    {"ga", "ga"}, {"gai", "gl"}, {"gan", "gj"}, {"gang", "gh"}, {"gao", "gk"},
    {"ge", "ge"}, {"gei", "gz"}, {"gen", "gf"}, {"geng", "gg"}, {"gong", "gs"},
    {"gou", "gb"}, {"gu", "gu"}, {"gua", "gw"}, {"guai", "gy"}, {"guan", "gr"},
    {"guang", "gd"}, {"gui", "gv"}, {"gun", "gp"}, {"guo", "go"},
    {"ha", "ha"}, {"hai", "hl"}, {"han", "hj"}, {"hang", "hh"}, {"hao", "hk"},
    {"he", "he"}, {"hei", "hz"}, {"hen", "hf"}, {"heng", "hg"}, {"hong", "hs"},
    {"hou", "hb"}, {"hu", "hu"}, {"hua", "hw"}, {"huai", "hy"}, {"huan", "hr"},
    {"huang", "hd"}, {"hui", "hv"}, {"hun", "hp"}, {"huo", "ho"},
    {"ji", "ji"}, {"jia", "jw"}, {"jian", "jm"}, {"jiang", "jd"}, {"jiao", "jc"},
    {"jie", "jx"}, {"jin", "jn"}, {"jing", "jy"}, {"jiong", "js"}, {"jiu", "jq"},
    {"ju", "ju"}, {"juan", "jr"}, {"jue", "jx"}, {"jun", "jp"},
    {"ka", "ka"}, {"kai", "kl"}, {"kan", "kj"}, {"kang", "kh"}, {"kao", "kk"},
    {"ke", "ke"}, {"kei", "kz"}, {"ken", "kf"}, {"keng", "kg"}, {"kong", "ks"},
    {"kou", "kb"}, {"ku", "ku"}, {"kua", "kw"}, {"kuai", "ky"}, {"kuan", "kr"},
    {"kuang", "kd"}, {"kui", "kv"}, {"kun", "kp"}, {"kuo", "ko"},
    {"la", "la"}, {"lai", "ll"}, {"lan", "lj"}, {"lang", "lh"}, {"lao", "lk"},
    {"le", "le"}, {"lei", "lz"}, {"leng", "lg"}, {"li", "li"}, {"lia", "lw"},
    {"lian", "lm"}, {"liang", "ld"}, {"liao", "lc"}, {"lie", "lx"}, {"lin", "ln"},
    {"ling", "ly"}, {"liu", "lq"}, {"lo", "lo"}, {"long", "ls"}, {"lou", "lb"},
    {"lu", "lu"}, {"luan", "lr"}, {"lue", "lx"}, {"lun", "lp"}, {"luo", "lo"},
    {"lv", "lv"}, {"lve", "lx"},
    {"ma", "ma"}, {"mai", "ml"}, {"man", "mj"}, {"mang", "mh"}, {"mao", "mk"},
    {"me", "me"}, {"mei", "mz"}, {"men", "mf"}, {"meng", "mg"}, {"mi", "mi"},
    {"mian", "mm"}, {"miao", "mc"}, {"mie", "mx"}, {"min", "mn"}, {"ming", "my"},
    {"miu", "mq"}, {"mo", "mo"}, {"mou", "mb"}, {"mu", "mu"},
    {"na", "na"}, {"nai", "nl"}, {"nan", "nj"}, {"nang", "nh"}, {"nao", "nk"},
    {"ne", "ne"}, {"nei", "nz"}, {"nen", "nf"}, {"neng", "ng"}, {"ni", "ni"},
    {"nian", "nm"}, {"niang", "nd"}, {"niao", "nc"}, {"nie", "nx"}, {"nin", "nn"},
    {"ning", "ny"}, {"niu", "nq"}, {"nong", "ns"}, {"nou", "nb"}, {"nu", "nu"},
    {"nuan", "nr"}, {"nue", "nx"}, {"nuo", "no"}, {"nv", "nv"}, {"nve", "nx"},
    {"o", "oo"}, {"ou", "ou"},
    {"pa", "pa"}, {"pai", "pl"}, {"pan", "pj"}, {"pang", "ph"}, {"pao", "pk"},
    {"pei", "pz"}, {"pen", "pf"}, {"peng", "pg"}, {"pi", "pi"}, {"pian", "pm"},
    {"piao", "pc"}, {"pie", "px"}, {"pin", "pn"}, {"ping", "py"}, {"po", "po"},
    {"pou", "pb"}, {"pu", "pu"},
    {"qi", "qi"}, {"qia", "qw"}, {"qian", "qm"}, {"qiang", "qd"}, {"qiao", "qc"},
    {"qie", "qx"}, {"qin", "qn"}, {"qing", "qy"}, {"qiong", "qs"}, {"qiu", "qq"},
    {"qu", "qu"}, {"quan", "qr"}, {"que", "qx"}, {"qun", "qp"},
    {"ran", "rj"}, {"rang", "rh"}, {"rao", "rk"}, {"re", "re"}, {"ren", "rf"},
    {"reng", "rg"}, {"ri", "ri"}, {"rong", "rs"}, {"rou", "rb"}, {"ru", "ru"},
    {"rua", "rw"}, {"ruan", "rr"}, {"rui", "rv"}, {"run", "rp"}, {"ruo", "ro"},
    {"sa", "sa"}, {"sai", "sl"}, {"san", "sj"}, {"sang", "sh"}, {"sao", "sk"},
    {"se", "se"}, {"sen", "sf"}, {"seng", "sg"},
    {"sha", "ua"}, {"shai", "ul"}, {"shan", "uj"}, {"shang", "uh"}, {"shao", "uk"},
    {"she", "ue"}, {"shei", "uz"}, {"shen", "uf"}, {"sheng", "ug"}, {"shi", "ui"},
    {"shou", "ub"}, {"shu", "uu"}, {"shua", "uw"}, {"shuai", "uy"}, {"shuan", "ur"},
    {"shuang", "ud"}, {"shui", "uv"}, {"shun", "up"}, {"shuo", "uo"},
    {"si", "si"}, {"song", "ss"}, {"sou", "sb"}, {"su", "su"}, {"suan", "sr"},
    {"sui", "sv"}, {"sun", "sp"}, {"suo", "so"},
    {"ta", "ta"}, {"tai", "tl"}, {"tan", "tj"}, {"tang", "th"}, {"tao", "tk"},
    {"te", "te"}, {"tei", "tz"}, {"teng", "tg"}, {"ti", "ti"}, {"tian", "tm"},
    {"tiao", "tc"}, {"tie", "tx"}, {"ting", "ty"}, {"tong", "ts"}, {"tou", "tb"},
    {"tu", "tu"}, {"tuan", "tr"}, {"tui", "tv"}, {"tun", "tp"}, {"tuo", "to"},
    {"wa", "wa"}, {"wai", "wl"}, {"wan", "wj"}, {"wang", "wh"}, {"wei", "wz"},
    {"wen", "wf"}, {"weng", "wg"}, {"wo", "wo"}, {"wu", "wu"},
    {"xi", "xi"}, {"xia", "xw"}, {"xian", "xm"}, {"xiang", "xd"}, {"xiao", "xc"},
    {"xie", "xx"}, {"xin", "xn"}, {"xing", "xy"}, {"xiong", "xs"}, {"xiu", "xq"},
    {"xu", "xu"}, {"xuan", "xr"}, {"xue", "xx"}, {"xun", "xp"},
    {"ya", "ya"}, {"yan", "yj"}, {"yang", "yh"}, {"yao", "yk"}, {"ye", "ye"},
    {"yi", "yi"}, {"yin", "yn"}, {"ying", "yg"}, {"yo", "yo"}, {"yong", "ys"},
    {"you", "yb"}, {"yu", "yu"}, {"yuan", "yr"}, {"yue", "yx"}, {"yun", "yp"},
    {"za", "za"}, {"zai", "zl"}, {"zan", "zj"}, {"zang", "zh"}, {"zao", "zk"},
    {"ze", "ze"}, {"zei", "zz"}, {"zen", "zf"}, {"zeng", "zg"},
    {"zha", "va"}, {"zhai", "vl"}, {"zhan", "vj"}, {"zhang", "vh"}, {"zhao", "vk"},
    {"zhe", "ve"}, {"zhei", "vz"}, {"zhen", "vf"}, {"zheng", "vg"}, {"zhi", "vi"},
    {"zhong", "vs"}, {"zhou", "vb"}, {"zhu", "vu"}, {"zhua", "vw"}, {"zhuai", "vy"},
    {"zhuan", "vr"}, {"zhuang", "vd"}, {"zhui", "vv"}, {"zhun", "vp"}, {"zhuo", "vo"},
    {"zi", "zi"}, {"zong", "zs"}, {"zou", "zb"}, {"zu", "zu"}, {"zuan", "zr"},
    {"zui", "zv"}, {"zun", "zp"}, {"zuo", "zo"},
};

const std::unordered_map<std::string, std::string>& get_full_to_zrm() {
    static const auto* map = []() {
        auto* m = new std::unordered_map<std::string, std::string>();
        for (const auto& e : kSyllables) {
            (*m)[e.full] = e.zrm;
        }
        // Common aliases
        (*m)["nue"] = "nx";
        (*m)["lue"] = "lx";
        (*m)["ju"] = "ju";
        (*m)["jv"] = "ju";
        (*m)["qu"] = "qu";
        (*m)["qv"] = "qu";
        (*m)["xu"] = "xu";
        (*m)["xv"] = "xu";
        (*m)["yu"] = "yu";
        (*m)["yv"] = "yu";
        (*m)["jve"] = "jx";
        (*m)["qve"] = "qx";
        (*m)["xve"] = "xx";
        (*m)["yve"] = "yx";
        (*m)["jvan"] = "jr";
        (*m)["qvan"] = "qr";
        (*m)["xvan"] = "xr";
        (*m)["yvan"] = "yr";
        (*m)["jvn"] = "jp";
        (*m)["qvn"] = "qp";
        (*m)["xvn"] = "xp";
        (*m)["yvn"] = "yp";
        return m;
    }();
    return *map;
}

// Build reverse map from ZRM code -> primary full pinyin (preferring shortest/most standard).
const std::unordered_map<std::string, std::string>& get_zrm_to_full() {
    static const auto* map = []() {
        auto* m = new std::unordered_map<std::string, std::string>();
        for (const auto& e : kSyllables) {
            auto it = m->find(e.zrm);
            if (it == m->end()) {
                (*m)[e.zrm] = e.full;
            } else {
                // Prefer non-v forms like jue over jve, and standard forms
                if (std::string(e.full).find('v') == std::string::npos &&
                    it->second.find('v') != std::string::npos) {
                    it->second = e.full;
                }
            }
        }
        return m;
    }();
    return *map;
}

// Double pinyin scheme conversion:
// Given a 2-letter code in Flypy / MSPY / Sogou, convert to standard full pinyin,
// then look up ZRM.
std::string dp_to_full_pinyin(PinyinScheme scheme, const std::string& code) {
    if (code.size() != 2) return "";
    char i = std::tolower(static_cast<unsigned char>(code[0]));
    char f = std::tolower(static_cast<unsigned char>(code[1]));
    if (i < 'a' || i > 'z' || f < 'a' || f > 'z') return "";

    if (scheme == PinyinScheme::Ziranma) {
        const auto& z2f = get_zrm_to_full();
        auto it = z2f.find(std::string{i, f});
        return it != z2f.end() ? it->second : "";
    }

    // Zero-initial handling per scheme
    if (scheme == PinyinScheme::Flypy) {
        // Flypy zero-initial: a/e/o repeated, 2-letter kept, ang->ah, eng->eg
        std::string s{i, f};
        if (s == "aa") return "a";
        if (s == "ee") return "e";
        if (s == "oo") return "o";
        if (s == "ah") return "ang";
        if (s == "eg") return "eng";
        if (s == "ai" || s == "an" || s == "ao" || s == "ei" ||
            s == "en" || s == "er" || s == "ou") {
            return s;
        }
    } else if (scheme == PinyinScheme::MSPY || scheme == PinyinScheme::Sogou) {
        // MSPY / Sogou zero-initial starts with 'o'
        if (i == 'o') {
            if (f == 'a') return "a";
            if (f == 'e') return "e";
            if (f == 'o') return "o";
            if (f == 'i') return "ai";
            if (f == 'j') return "an";
            if (f == 'h') return "ang";
            if (f == 'k') return "ao";
            if (f == 'z') return "ei";
            if (f == 'f') return "en";
            if (f == 'g') return "eng";
            if (f == 'r') return "er";
            if (f == 'b') return "ou";
            if (scheme == PinyinScheme::Sogou && f == 'l') return "ai";
        }
    }

    // Initial mapping
    std::string init;
    if (i == 'v') init = "zh";
    else if (i == 'i') init = "ch";
    else if (i == 'u') init = "sh";
    else if (i == 'o') return "";  // 'o' is not a consonant initial
    else init = std::string(1, i);

    // Candidate finals for key `f` in each scheme
    std::vector<std::string> finals;
    if (scheme == PinyinScheme::Flypy) {
        switch (f) {
            case 'q': finals = {"iu"}; break;
            case 'w': finals = {"ei"}; break;
            case 'e': finals = {"e"}; break;
            case 'r': finals = {"uan"}; break;
            case 't': finals = {"ue", "ve"}; break;
            case 'y': finals = {"un"}; break;
            case 'u': finals = {"u"}; break;
            case 'i': finals = {"i"}; break;
            case 'o': finals = {"o", "uo"}; break;
            case 'p': finals = {"ie"}; break;
            case 'a': finals = {"a"}; break;
            case 's': finals = {"ong", "iong"}; break;
            case 'd': finals = {"ai"}; break;
            case 'f': finals = {"en"}; break;
            case 'g': finals = {"eng"}; break;
            case 'h': finals = {"ang"}; break;
            case 'j': finals = {"an"}; break;
            case 'k': finals = {"uai", "ing"}; break;
            case 'l': finals = {"iang", "uang"}; break;
            case 'z': finals = {"ou"}; break;
            case 'x': finals = {"ia", "ua"}; break;
            case 'c': finals = {"ao"}; break;
            case 'v': finals = {"ui", "v"}; break;
            case 'b': finals = {"in"}; break;
            case 'n': finals = {"iao"}; break;
            case 'm': finals = {"ian"}; break;
        }
    } else if (scheme == PinyinScheme::MSPY) {
        switch (f) {
            case 'q': finals = {"iu"}; break;
            case 'w': finals = {"ia", "ua"}; break;
            case 'e': finals = {"e"}; break;
            case 'r': finals = {"uan"}; break;
            case 't': finals = {"ue"}; break;
            case 'y': finals = {"uai", "v"}; break;
            case 'u': finals = {"u"}; break;
            case 'i': finals = {"i"}; break;
            case 'o': finals = {"o", "uo"}; break;
            case 'p': finals = {"un"}; break;
            case 'a': finals = {"a"}; break;
            case 's': finals = {"ong", "iong"}; break;
            case 'd': finals = {"iang", "uang"}; break;
            case 'f': finals = {"en"}; break;
            case 'g': finals = {"eng"}; break;
            case 'h': finals = {"ang"}; break;
            case 'j': finals = {"an"}; break;
            case 'k': finals = {"ao"}; break;
            case 'l': finals = {"ai"}; break;
            case ';': finals = {"ing"}; break;
            case 'z': finals = {"ei"}; break;
            case 'x': finals = {"ie"}; break;
            case 'c': finals = {"iao"}; break;
            case 'v': finals = {"ui", "ve"}; break;
            case 'b': finals = {"ou"}; break;
            case 'n': finals = {"in"}; break;
            case 'm': finals = {"ian"}; break;
        }
    } else if (scheme == PinyinScheme::Sogou) {
        switch (f) {
            case 'q': finals = {"iu"}; break;
            case 'w': finals = {"ia", "ua"}; break;
            case 'e': finals = {"e"}; break;
            case 'r': finals = {"uan"}; break;
            case 't': finals = {"ue"}; break;
            case 'y': finals = {"uai", "v"}; break;
            case 'u': finals = {"u"}; break;
            case 'i': finals = {"i"}; break;
            case 'o': finals = {"o", "uo"}; break;
            case 'p': finals = {"un"}; break;
            case 'a': finals = {"a"}; break;
            case 's': finals = {"ong", "iong"}; break;
            case 'd': finals = {"iang", "uang"}; break;
            case 'f': finals = {"en"}; break;
            case 'g': finals = {"eng"}; break;
            case 'h': finals = {"ang"}; break;
            case 'j': finals = {"an"}; break;
            case 'k': finals = {"ao"}; break;
            case 'l': finals = {"ai"}; break;
            case 'z': finals = {"ei"}; break;
            case 'x': finals = {"ie"}; break;
            case 'c': finals = {"iao"}; break;
            case 'v': finals = {"ui", "ve"}; break;
            case 'b': finals = {"ou"}; break;
            case 'n': finals = {"in"}; break;
            case 'm': finals = {"ian"}; break;
        }
    }

    const auto& f2z = get_full_to_zrm();
    for (const auto& fin : finals) {
        std::string cand = init + fin;
        if (f2z.count(cand)) return cand;
    }
    return "";
}

std::string normalize_full_pinyin_for_libime(std::string syl) {
    if (syl.size() >= 2 &&
        (syl[0] == 'j' || syl[0] == 'q' || syl[0] == 'x' || syl[0] == 'y') &&
        syl[1] == 'v') {
        syl[1] = 'u';
    } else if (syl == "nue") {
        return "nve";
    } else if (syl == "lue") {
        return "lve";
    }
    return syl;
}

const std::unordered_set<std::string>& get_valid_prefixes() {
    static const auto* set = []() {
        auto* s = new std::unordered_set<std::string>();
        for (const auto& kv : get_full_to_zrm()) {
            const std::string& syl = kv.first;
            for (size_t len = 1; len <= syl.size(); ++len) {
                s->insert(syl.substr(0, len));
            }
        }
        return s;
    }();
    return *set;
}

}  // namespace

bool is_valid_full_pinyin(const std::string& syl) {
    return get_full_to_zrm().count(syl) > 0;
}

std::string full_pinyin_to_zrm(const std::string& syl) {
    const auto& m = get_full_to_zrm();
    auto it = m.find(syl);
    return it != m.end() ? it->second : "";
}

bool double_pinyin_to_zrm_and_full(PinyinScheme scheme,
                                   const std::string& dp_code,
                                   std::string* out_zrm,
                                   std::string* out_full) {
    std::string full = dp_to_full_pinyin(scheme, dp_code);
    if (full.empty()) return false;
    std::string zrm = full_pinyin_to_zrm(full);
    if (zrm.empty()) return false;
    if (out_zrm) *out_zrm = zrm;
    if (out_full) *out_full = full;
    return true;
}

std::vector<SyllableSpan> segment_pinyin(const std::string& input, PinyinScheme scheme) {
    std::vector<SyllableSpan> result;
    if (input.empty()) return result;

    if (scheme != PinyinScheme::FullPinyin) {
        // Double pinyin: 2 letters per syllable, `'` resets boundary
        size_t i = 0;
        while (i < input.size()) {
            if (input[i] == '\'') {
                ++i;
                continue;
            }
            if (i + 1 < input.size() && input[i + 1] != '\'') {
                std::string code = {
                    static_cast<char>(std::tolower(static_cast<unsigned char>(input[i]))),
                    static_cast<char>(std::tolower(static_cast<unsigned char>(input[i + 1])))};
                std::string zrm, full;
                if (double_pinyin_to_zrm_and_full(scheme, code, &zrm, &full)) {
                    result.push_back({full, zrm, i, i + 2, false});
                } else {
                    result.push_back({code, "", i, i + 2, true});
                }
                i += 2;
            } else {
                std::string ch(1, static_cast<char>(std::tolower(static_cast<unsigned char>(input[i]))));
                result.push_back({ch, "", i, i + 1, true});
                ++i;
            }
        }
        return result;
    }

    // Full pinyin: segment each `'`-separated chunk via DP
    const auto& f2z = get_full_to_zrm();
    const auto& prefixes = get_valid_prefixes();

    auto segment_chunk = [&](size_t base, const std::string& chunk) {
        const size_t n = chunk.size();
        if (n == 0) return;

        // DP cost: minimize (num_syllables * 100 + abbrev_count * 10000 - sum_len_sq)
        // Prefer fewer syllables, complete syllables over abbrev, and longer syllables first.
        struct State {
            int cost = std::numeric_limits<int>::max() / 2;
            size_t prev = 0;
            bool is_abbrev = false;
        };
        std::vector<State> dp(n + 1);
        dp[0].cost = 0;

        for (size_t i = 0; i < n; ++i) {
            if (dp[i].cost >= std::numeric_limits<int>::max() / 2) continue;
            // Try complete syllables of length 1..6
            for (size_t len = 1; len <= 6 && i + len <= n; ++len) {
                std::string sub = chunk.substr(i, len);
                if (f2z.count(sub)) {
                    int step_cost = 1000 - static_cast<int>(len * len);
                    // Slight penalty for splitting "xian" -> "xi"+"an" vs "xian" is already handled by len*len
                    if (dp[i].cost + step_cost < dp[i + len].cost) {
                        dp[i + len] = {dp[i].cost + step_cost, i, false};
                    }
                }
            }
            // Try partial/abbrev prefix:
            // - 1-letter initial (e.g. 'n' in 'nh')
            // - trailing partial prefix at end of chunk (e.g. 'zh', 'jin'->complete, 'tia'->partial)
            for (size_t len = 1; len <= 5 && i + len <= n; ++len) {
                if (len > 1 && i + len < n) continue;  // multi-char partial only allowed at very end
                std::string sub = chunk.substr(i, len);
                if (!f2z.count(sub) && prefixes.count(sub)) {
                    int step_cost = (i + len == n) ? 5000 - static_cast<int>(len * 10) : 20000;
                    if (dp[i].cost + step_cost < dp[i + len].cost) {
                        dp[i + len] = {dp[i].cost + step_cost, i, true};
                    }
                }
            }
        }

        if (dp[n].cost >= std::numeric_limits<int>::max() / 2) {
            // Fallback: treat entire chunk as raw
            result.push_back({chunk, "", base, base + n, true});
            return;
        }

        std::vector<SyllableSpan> rev;
        size_t cur = n;
        while (cur > 0) {
            size_t prev = dp[cur].prev;
            std::string sub = chunk.substr(prev, cur - prev);
            std::string zrm = dp[cur].is_abbrev ? "" : full_pinyin_to_zrm(sub);
            rev.push_back({normalize_full_pinyin_for_libime(sub), zrm,
                           base + prev, base + cur, dp[cur].is_abbrev});
            cur = prev;
        }
        std::reverse(rev.begin(), rev.end());
        for (auto& s : rev) result.push_back(std::move(s));
    };

    size_t start = 0;
    while (start < input.size()) {
        if (input[start] == '\'') {
            ++start;
            continue;
        }
        size_t end = input.find('\'', start);
        if (end == std::string::npos) end = input.size();
        std::string chunk;
        chunk.reserve(end - start);
        for (size_t k = start; k < end; ++k) {
            chunk.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(input[k]))));
        }
        segment_chunk(start, chunk);
        start = end + 1;
    }

    return result;
}

std::string to_libime_pinyin(const std::vector<SyllableSpan>& spans) {
    std::string out;
    for (size_t i = 0; i < spans.size(); ++i) {
        if (i > 0) out.push_back('\'');
        out += spans[i].full_pinyin;
    }
    return out;
}

}  // namespace sunmao
