#include "../core/sunmao_engine.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#ifndef _WIN32
#include <termios.h>
#include <unistd.h>
#else
#include <conio.h>
#endif
#include <vector>

namespace {

#ifndef _WIN32
struct RawTermGuard {
    termios orig{};
    bool active = false;
    RawTermGuard() {
        if (isatty(STDIN_FILENO)) {
            tcgetattr(STDIN_FILENO, &orig);
            termios raw = orig;
            raw.c_lflag &= ~(ICANON | ECHO);
            raw.c_cc[VMIN] = 1;
            raw.c_cc[VTIME] = 0;
            tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);
            active = true;
        }
    }
    ~RawTermGuard() {
        if (active) tcsetattr(STDIN_FILENO, TCSAFLUSH, &orig);
    }
};

double get_rss_mb() {
    std::ifstream ifs("/proc/self/status");
    std::string line;
    while (std::getline(ifs, line)) {
        if (line.rfind("VmRSS:", 0) == 0) {
            std::istringstream iss(line.substr(6));
            long kb = 0;
            iss >> kb;
            return static_cast<double>(kb) / 1024.0;
        }
    }
    return 0.0;
}
#else
struct RawTermGuard {};
double get_rss_mb() { return 0.0; }
#endif

sunmao::PinyinScheme parse_scheme(const std::string& s) {
    if (s == "zrm") return sunmao::PinyinScheme::Ziranma;
    if (s == "flypy") return sunmao::PinyinScheme::Flypy;
    if (s == "mspy") return sunmao::PinyinScheme::MSPY;
    if (s == "sogou") return sunmao::PinyinScheme::Sogou;
    return sunmao::PinyinScheme::FullPinyin;
}

int run_bench(sunmao::SunmaoEngine& engine) {
    struct Case {
        const char* context;
        const char* pinyin;
        const char* expected;
    };
    static const Case kCases[] = {
        {"", "jintiantianqizhenhao", "今天天气真好"},
        {"", "womingtianqubeijingchuchai", "我明天去北京出差"},
        {"", "zhegedianyingfeichanghaokan", "这个电影非常好看"},
        {"", "qingwenxishoujianzainali", "请问洗手间在哪里"},
        {"", "womendouzairenzhengongzuo", "我们都在认真工作"},
        {"", "xianzaishishangwushidianban", "现在是上午十点半"},
        {"", "mingtianxiawuyouyigehuiyi", "明天下午有一个会议"},
        {"", "tamenjuedingqushanghai", "他们决定去上海"},
        {"", "zhejianshiqinghenzhongyao", "这件事情很重要"},
        {"", "woxihuanchiguangdongcai", "我喜欢吃广东菜"},
        {"", "qingbangwodakaikongtiao", "请帮我打开空调"},
        {"", "diannaoxingnengfeichangqiangda", "电脑性能非常强大"},
        {"", "keyuanjiuduikexuejishuhenyouxingqu", "科研人员对科学技术很有兴趣"},  // intentional typo check? No, use exact pinyin below
        {"", "womenduiweilaichongmanxinxin", "我们对未来充满信心"},
        {"", "kuailedechengzhang", "快乐地成长"},
        {"", "paozhefeikuai", "跑着飞快"},
        {"", "tafeichanggaoxingdehuidaojia", "他非常高兴地回到家"},
        {"", "zhebenshudeneironghenfengfu", "这本书的内容很丰富"},
        {"", "taxiedefeichangrenzhen", "他写得非常认真"},
        {"", "rengongzhinengzhengzaigaibianshijie", "人工智能正在改变世界"},
        {"", "kaiyuanruanjianshequfeichanghuoyue", "开源软件社区非常活跃"},
        {"", "womeitiandouzaixuexixindezhishi", "我每天都在学习新的知识"},
        {"", "zhegefangfafeichangyouxiao", "这个方法非常有效"},
        {"", "qingbaozhengwangluolianjiezhengchang", "请保证网络连接正常"},
        {"", "dajiazaizhereliaotian", "大家在这儿聊天"},
        {"", "waxiangchiwucan", "我想吃午餐"},
        {"", "nizhidaozhegewenjianzainalima", "你知道这个文件在哪里吗"},
        {"", "xiedezhenbucuo", "写得真不错"},
        {"", "manmandizouguoqu", "慢慢地走过去"},
        {"", "zhongwenpingyingshurufa", "中文拼音输入法"},
    };

    // Replace the 2 slightly off pinyin test strings with clean ones
    std::vector<Case> cases;
    for (const auto& c : kCases) cases.push_back(c);
    cases[12] = {"", "keyanrenyuanduikexuejishuhenyouxingqu", "科研人员对科学技术很有兴趣"};
    cases[15] = {"", "tapaodefeichangkuai", "他跑得非常快"};
    cases[24] = {"", "dajiazaiyiqiliaotian", "大家在一起聊天"};
    cases[25] = {"", "woxiangchiwufan", "我想吃午饭"};
    cases[29] = {"", "zhongwenpinyinshurufa", "中文拼音输入法"};

    int exact_match = 0;
    std::vector<double> key_latencies;
    key_latencies.reserve(1024);

    for (size_t i = 0; i < cases.size(); ++i) {
        engine.reset();
        engine.clear_context();
        if (cases[i].context[0] != '\0') {
            engine.evaluate_pinyin("", cases[i].context);
        }

        std::string py = cases[i].pinyin;
        for (char ch : py) {
            auto t0 = std::chrono::steady_clock::now();
            engine.handle_char(ch);
            auto t1 = std::chrono::steady_clock::now();
            double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
            key_latencies.push_back(ms);
        }

        auto snap = engine.snapshot();
        bool ok = (snap.sentence == cases[i].expected);
        if (ok) ++exact_match;
        std::cout << (ok ? "[PASS] " : "[DIFF] ")
                  << std::setw(2) << (i + 1) << ". "
                  << py << " -> " << snap.sentence;
        if (!ok) std::cout << " (expected: " << cases[i].expected << ")";
        std::cout << "\n";
    }

    std::sort(key_latencies.begin(), key_latencies.end());
    double sum = 0.0;
    for (double v : key_latencies) sum += v;
    double mean = key_latencies.empty() ? 0.0 : sum / key_latencies.size();
    double p50 = key_latencies.empty() ? 0.0 : key_latencies[key_latencies.size() / 2];
    double p99 = key_latencies.empty() ? 0.0 : key_latencies[(key_latencies.size() * 99) / 100];

    std::cout << "\n=== 榫卯-Linux Benchmark ===\n";
    std::cout << "Sentences : " << exact_match << " / " << cases.size()
              << " (" << std::fixed << std::setprecision(1)
              << (100.0 * exact_match / cases.size()) << "%)\n";
    std::cout << "Keystrokes: " << key_latencies.size() << "\n";
    std::cout << "Latency   : mean=" << std::setprecision(2) << mean
              << " ms, p50=" << p50 << " ms, p99=" << p99 << " ms\n";
    std::cout << "Memory RSS: " << std::setprecision(1) << get_rss_mb() << " MB\n";
    return 0;
}

void render_interactive(const sunmao::SunmaoEngine& engine, const std::string& committed) {
    auto snap = engine.snapshot();
    // Clear screen and move home
    std::cout << "\033[2J\033[H";
    std::cout << "=== 榫卯 Linux (双模型: 中文 GPT-2 + 英文 GPT-2) ===\n";
    std::cout << "操作: Ctrl+E 切换中/英 | Tab/Shift+Tab 跳块 | 1-9 选词 | Space 上屏 | Enter 原文 | Ctrl+C 退出\n";
    std::cout << "模式: " << (snap.mode == sunmao::InputMode::English ? "\033[36m英文 AI\033[0m" : "\033[32m中文 AI\033[0m")
              << " | 中文LM:" << (snap.lm_ready ? "就绪" : "无")
              << " 英文LM:" << (snap.en_lm_ready ? "就绪" : "无")
              << " | 末键耗时: " << std::fixed << std::setprecision(2) << snap.last_latency_ms << " ms\n";
    std::cout << "------------------------------------------------------\n";
    std::cout << "已上屏: " << committed << "\n";
    std::cout << (snap.mode == sunmao::InputMode::English ? "输入中: " : "拼音串: ") << snap.raw_input << "\n";
    if (snap.mode == sunmao::InputMode::Chinese) {
        std::cout << "整句  : ";
        for (size_t i = 0; i < snap.blocks.size(); ++i) {
            const auto& b = snap.blocks[i];
            if (static_cast<int>(i) == snap.focus_block) {
                std::cout << "\033[7m" << b.text << "\033[0m";
            } else if (b.uncertain) {
                std::cout << "\033[33m" << b.text << "\033[0m";
            } else {
                std::cout << b.text;
            }
            if (i + 1 < snap.blocks.size()) std::cout << " ";
        }
        std::cout << "\n";
    }
    std::cout << "候选  :\n";
    for (size_t i = 0; i < snap.candidates.size() && i < 9; ++i) {
        std::cout << "  " << (i + 1) << ". " << snap.candidates[i].text;
        if (!snap.candidates[i].comment.empty()) {
            std::cout << " [" << snap.candidates[i].comment << "]";
        }
        std::cout << "\n";
    }
    std::cout << std::flush;
}

}  // namespace

int main(int argc, char** argv) {
    sunmao::EngineConfig cfg;
    bool bench_mode = false;
    std::string eval_py;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--bench") {
            bench_mode = true;
        } else if (arg == "--eval" && i + 1 < argc) {
            eval_py = argv[++i];
        } else if (arg == "--model-dir" && i + 1 < argc) {
            cfg.model_dir = argv[++i];
        } else if (arg == "--threads" && i + 1 < argc) {
            cfg.threads = std::stoi(argv[++i]);
        } else if (arg == "--beam" && i + 1 < argc) {
            cfg.beam_width = std::stoi(argv[++i]);
        } else if (arg == "--scheme" && i + 1 < argc) {
            cfg.scheme = parse_scheme(argv[++i]);
        } else if (arg == "--mode" && i + 1 < argc) {
            std::string m = argv[++i];
            if (m == "en" || m == "english") cfg.mode = sunmao::InputMode::English;
        } else if (arg == "--help" || arg == "-h") {
            std::cout << "Usage: sunmao-cli [--bench] [--eval <pinyin>] [--mode zh|en] [--scheme full|zrm|flypy|mspy|sogou] [--model-dir <dir>] [--threads N] [--beam N]\n";
            return 0;
        }
    }

    sunmao::SunmaoEngine engine;
    if (!engine.init(cfg, false)) {
        std::cerr << "Failed to initialize libime dictionary/LM.\n";
        return 1;
    }

    if (bench_mode) {
        return run_bench(engine);
    }

    if (!eval_py.empty()) {
        auto res = engine.evaluate_pinyin(eval_py);
        std::cout << res.sentence << "\n";
        for (size_t i = 0; i < res.blocks.size(); ++i) {
            const auto& b = res.blocks[i];
            std::cout << "  [" << i << "] " << b.text << " (share=" << std::fixed << std::setprecision(2) << b.share;
            if (b.uncertain) std::cout << ", uncertain, alt=" << b.alt_text;
            std::cout << ")\n";
        }
        return 0;
    }

    RawTermGuard guard;
    std::string committed;
    render_interactive(engine, committed);

    while (true) {
        char c = 0;
#ifdef _WIN32
        int ch = _getch();
        if (ch <= 0) break;
        c = static_cast<char>(ch);
        if (c == 3) break;  // Ctrl+C
        if (c == 5) {       // Ctrl+E toggles Chinese/English mode
            engine.toggle_mode();
            render_interactive(engine, committed);
            continue;
        }
        if (c == 27) {
            engine.reset();
        } else if (c == '\t') {
#else
        if (read(STDIN_FILENO, &c, 1) <= 0) break;
        if (c == 3) break;  // Ctrl+C
        if (c == 5) {       // Ctrl+E toggles Chinese/English mode
            engine.toggle_mode();
            render_interactive(engine, committed);
            continue;
        }

        if (c == 27) {
            // Check escape sequence (Shift+Tab is ESC [ Z)
            fd_set fds;
            FD_ZERO(&fds);
            FD_SET(STDIN_FILENO, &fds);
            timeval tv{0, 20000};
            if (select(STDIN_FILENO + 1, &fds, nullptr, nullptr, &tv) > 0) {
                char seq[2] = {0, 0};
                if (read(STDIN_FILENO, &seq[0], 1) == 1 && seq[0] == '[' &&
                    read(STDIN_FILENO, &seq[1], 1) == 1 && seq[1] == 'Z') {
                    engine.handle_tab(true);
                }
            } else {
                engine.reset();
            }
        } else if (c == '\t') {
#endif
            engine.handle_tab(false);
        } else if (c == 127 || c == 8) {
            if (!engine.handle_backspace() && !committed.empty()) {
                // Pop one UTF-8 char from committed
                while (!committed.empty() && (static_cast<unsigned char>(committed.back()) & 0xC0) == 0x80) {
                    committed.pop_back();
                }
                if (!committed.empty()) committed.pop_back();
            }
        } else if (c == ' ') {
            if (engine.has_input()) committed += engine.handle_space();
            else committed.push_back(' ');
        } else if (c == '\r' || c == '\n') {
            if (engine.has_input()) committed += engine.handle_enter();
            else committed.push_back('\n');
        } else if (c >= '1' && c <= '9') {
            if (engine.has_input() || engine.mode() == sunmao::InputMode::English) {
                auto snap = engine.snapshot();
                if (engine.handle_digit(c - '0') && snap.focus_block < 0) {
                    committed += engine.handle_space();
                }
            } else {
                committed.push_back(c);
            }
        } else {
            if (!engine.handle_char(c)) {
                committed.push_back(c);
            }
        }
        render_interactive(engine, committed);
    }
    std::cout << "\n";
    return 0;
}
