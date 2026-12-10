#include "sunmao_fcitx5.h"

#include <fcitx-utils/log.h>
#include <fcitx-utils/standardpath.h>
#include <fcitx/candidatelist.h>
#include <fcitx/inputpanel.h>
#include <fcitx/userinterfacemanager.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

namespace sunmao {

namespace {

constexpr int kCollapsedPageSize = 7;
constexpr int kGridCols = 5;
constexpr int kGridRows = 5;
constexpr int kExpandedPageSize = kGridCols * kGridRows;

class SunmaoCandidateWord : public fcitx::CandidateWord {
public:
    SunmaoCandidateWord(SunmaoFcitx5Engine* engine, size_t globalIndex, std::string text, std::string comment)
        : fcitx::CandidateWord(fcitx::Text(comment.empty() ? text : (text + " · " + comment))),
          engine_(engine),
          globalIndex_(globalIndex) {}

    void select(fcitx::InputContext* ic) const override {
        std::string committed = engine_->core().pick_candidate(globalIndex_);
        if (!committed.empty()) {
            ic->commitString(committed);
        }
        engine_->updateUI(ic);
    }

private:
    SunmaoFcitx5Engine* engine_;
    size_t globalIndex_;
};

PinyinScheme to_core_scheme(PinyinSchemeOption opt) {
    switch (opt) {
        case PinyinSchemeOption::FullPinyin: return PinyinScheme::FullPinyin;
        case PinyinSchemeOption::Ziranma: return PinyinScheme::Ziranma;
        case PinyinSchemeOption::Flypy: return PinyinScheme::Flypy;
        case PinyinSchemeOption::MSPY: return PinyinScheme::MSPY;
        case PinyinSchemeOption::Sogou: return PinyinScheme::Sogou;
    }
    return PinyinScheme::FullPinyin;
}

bool is_shift_key(fcitx::KeySym sym) {
    return sym == FcitxKey_Shift_L || sym == FcitxKey_Shift_R;
}

bool has_cmd_modifier(const fcitx::Key& key) {
    return key.states().testAny(fcitx::KeyStates{fcitx::KeyState::Ctrl_Alt} | fcitx::KeyState::Super);
}

std::string json_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    return out;
}

std::string chinese_punctuation(fcitx::KeySym sym, bool& doubleQuoteOpen, bool& singleQuoteOpen) {
    switch (sym) {
        case FcitxKey_comma: return "，";
        case FcitxKey_period: return "。";
        case FcitxKey_question: return "？";
        case FcitxKey_exclam: return "！";
        case FcitxKey_colon: return "：";
        case FcitxKey_semicolon: return "；";
        case FcitxKey_parenleft: return "（";
        case FcitxKey_parenright: return "）";
        case FcitxKey_bracketleft: return "【";
        case FcitxKey_bracketright: return "】";
        case FcitxKey_less: return "《";
        case FcitxKey_greater: return "》";
        case FcitxKey_backslash: return "、";
        case FcitxKey_asciicircum: return "……";
        case FcitxKey_underscore: return "——";
        case FcitxKey_dollar: return "￥";
        case FcitxKey_asciitilde: return "～";
        case FcitxKey_quotedbl: {
            std::string q = doubleQuoteOpen ? "“" : "”";
            doubleQuoteOpen = !doubleQuoteOpen;
            return q;
        }
        case FcitxKey_apostrophe: {
            std::string q = singleQuoteOpen ? "‘" : "’";
            singleQuoteOpen = !singleQuoteOpen;
            return q;
        }
        default: return "";
    }
}

char english_punctuation(fcitx::KeySym sym) {
    switch (sym) {
        case FcitxKey_comma: return ',';
        case FcitxKey_period: return '.';
        case FcitxKey_question: return '?';
        case FcitxKey_exclam: return '!';
        case FcitxKey_colon: return ':';
        case FcitxKey_semicolon: return ';';
        default: return 0;
    }
}

}  // namespace

SunmaoFcitx5Engine::SunmaoFcitx5Engine(fcitx::Instance* instance) : instance_(instance) {
    reloadConfig();

    EngineConfig cfg;
    cfg.scheme = to_core_scheme(config_.scheme.value());
    cfg.beam_width = config_.beamWidth.value();
    cfg.threads = config_.threads.value();
    cfg.repick = config_.repick.value();
    cfg.de_disambig = config_.deDisambig.value();
    cfg.model_dir = config_.modelDir.value();

    bool ok = engine_.init(cfg, true);
    FCITX_INFO() << "SunmaoFcitx5Engine init=" << ok << " scheme=" << static_cast<int>(cfg.scheme);

    uiSock_ = ::socket(AF_UNIX, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (const char* xdg = std::getenv("XDG_RUNTIME_DIR")) {
        uiSockPath_ = std::string(xdg) + "/sunmao-ui.sock";
    } else {
        uiSockPath_ = "/run/user/" + std::to_string(static_cast<unsigned long>(::getuid())) + "/sunmao-ui.sock";
    }
    if (const char* home = std::getenv("HOME")) {
        settingsPath_ = std::string(home) + "/.config/sunmao-ime/settings.json";
    }
    maybeReloadControlSettings();
}

SunmaoFcitx5Engine::~SunmaoFcitx5Engine() {
    if (uiSock_ >= 0) {
        ::close(uiSock_);
        uiSock_ = -1;
    }
}

void SunmaoFcitx5Engine::reloadConfig() {
    fcitx::readAsIni(config_, "conf/sunmao.conf");
}

void SunmaoFcitx5Engine::setConfig(const fcitx::RawConfig& config) {
    config_.load(config, true);
    fcitx::safeSaveAsIni(config_, "conf/sunmao.conf");
    syncEngineConfig();
}

void SunmaoFcitx5Engine::syncEngineConfig() {
    EngineConfig cfg;
    cfg.scheme = to_core_scheme(config_.scheme.value());
    cfg.beam_width = config_.beamWidth.value();
    cfg.threads = config_.threads.value();
    cfg.repick = config_.repick.value();
    cfg.de_disambig = config_.deDisambig.value();
    cfg.model_dir = config_.modelDir.value();
    engine_.update_config(cfg);
}

void SunmaoFcitx5Engine::maybeReloadControlSettings() {
    if (settingsPath_.empty()) return;
    struct stat st{};
    if (::stat(settingsPath_.c_str(), &st) != 0) return;
    long long mt = static_cast<long long>(st.st_mtim.tv_sec) * 1000000000LL + st.st_mtim.tv_nsec;
    if (mt == settingsMtime_) return;
    settingsMtime_ = mt;

    std::ifstream ifs(settingsPath_);
    if (!ifs.is_open()) return;
    std::string content((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());

    auto find_val = [&](const std::string& key) -> std::string {
        std::string pat = "\"" + key + "\"";
        size_t pos = content.find(pat);
        if (pos == std::string::npos) return "";
        pos = content.find(':', pos + pat.size());
        if (pos == std::string::npos) return "";
        ++pos;
        while (pos < content.size() && (content[pos] == ' ' || content[pos] == '\t')) ++pos;
        if (pos >= content.size()) return "";
        if (content[pos] == '"') {
            size_t end = content.find('"', pos + 1);
            return end == std::string::npos ? "" : content.substr(pos + 1, end - pos - 1);
        }
        size_t end = content.find_first_of(",}\n\r ", pos);
        return content.substr(pos, end - pos);
    };

    EngineConfig cfg;
    cfg.scheme = to_core_scheme(config_.scheme.value());
    cfg.beam_width = config_.beamWidth.value();
    cfg.repick = config_.repick.value();
    cfg.de_disambig = config_.deDisambig.value();
    cfg.auto_learn = true;

    std::string sch = find_val("scheme");
    if (sch == "full") cfg.scheme = PinyinScheme::FullPinyin;
    else if (sch == "zrm") cfg.scheme = PinyinScheme::Ziranma;
    else if (sch == "flypy") cfg.scheme = PinyinScheme::Flypy;
    else if (sch == "mspy") cfg.scheme = PinyinScheme::MSPY;
    else if (sch == "sogou") cfg.scheme = PinyinScheme::Sogou;

    std::string bw = find_val("beamWidth");
    if (!bw.empty()) {
        try { cfg.beam_width = std::clamp(std::stoi(bw), 4, 32); } catch (...) {}
    }
    std::string rp = find_val("repick");
    if (rp == "true" || rp == "false") cfg.repick = (rp == "true");
    std::string dd = find_val("deDisambig");
    if (dd == "true" || dd == "false") cfg.de_disambig = (dd == "true");
    std::string al = find_val("autoLearn");
    if (al == "true" || al == "false") cfg.auto_learn = (al == "true");

    engine_.update_config(cfg);
}

std::vector<fcitx::InputMethodEntry> SunmaoFcitx5Engine::listInputMethods() {
    std::vector<fcitx::InputMethodEntry> res;
    res.emplace_back("sunmao", "榫卯", "zh_CN", "sunmao");
    res.back().setNativeName("榫卯 AI")
              .setIcon("fcitx-pinyin")
              .setLabel("榫卯")
              .setConfigurable(true);
    return res;
}

std::string SunmaoFcitx5Engine::subModeLabelImpl(const fcitx::InputMethodEntry&,
                                               fcitx::InputContext&) {
    return engine_.mode() == InputMode::English ? "EN" : "中";
}

void SunmaoFcitx5Engine::activate(const fcitx::InputMethodEntry&,
                                fcitx::InputContextEvent& event) {
    maybeReloadControlSettings();
    shiftOnly_ = false;
    selectedCandidate_ = 0;
    expanded_ = false;
    page_ = 0;
    updateUI(event.inputContext());
}

void SunmaoFcitx5Engine::deactivate(const fcitx::InputMethodEntry& entry,
                                  fcitx::InputContextEvent& event) {
    shiftOnly_ = false;
    selectedCandidate_ = 0;
    expanded_ = false;
    page_ = 0;
    reset(entry, event);
}

void SunmaoFcitx5Engine::reset(const fcitx::InputMethodEntry&,
                             fcitx::InputContextEvent& event) {
    selectedCandidate_ = 0;
    expanded_ = false;
    page_ = 0;
    engine_.reset();
    updateUI(event.inputContext());
}

void SunmaoFcitx5Engine::keyEvent(const fcitx::InputMethodEntry&,
                                fcitx::KeyEvent& keyEvent) {
    maybeReloadControlSettings();
    auto* ic = keyEvent.inputContext();
    const auto& key = keyEvent.key();

    // Handle single Shift tap to toggle Chinese / English AI mode
    if (is_shift_key(key.sym())) {
        if (keyEvent.isRelease()) {
            if (shiftOnly_) {
                shiftOnly_ = false;
                if (engine_.has_input()) {
                    std::string committed = engine_.handle_enter();
                    if (!committed.empty()) ic->commitString(committed);
                }
                selectedCandidate_ = 0;
                expanded_ = false;
                page_ = 0;
                engine_.toggle_mode();
                updateUI(ic, true);
                ic->updateUserInterface(fcitx::UserInterfaceComponent::StatusArea);
            }
        } else {
            shiftOnly_ = !has_cmd_modifier(key);
        }
        return;
    }

    if (keyEvent.isRelease()) return;

    shiftOnly_ = false;

    // Ctrl+E also toggles Chinese / English AI mode
    if (key.states().test(fcitx::KeyState::Ctrl) &&
        (key.sym() == FcitxKey_e || key.sym() == FcitxKey_E)) {
        selectedCandidate_ = 0;
        expanded_ = false;
        page_ = 0;
        engine_.toggle_mode();
        keyEvent.filterAndAccept();
        updateUI(ic, true);
        ic->updateUserInterface(fcitx::UserInterfaceComponent::StatusArea);
        return;
    }

    if (has_cmd_modifier(key)) {
        return;
    }

    // CapsLock ON when idle: pass straight through as uppercase English
    if (!engine_.has_input() && key.states().test(fcitx::KeyState::CapsLock)) {
        return;
    }

    const bool is_en = (engine_.mode() == InputMode::English);

    if (!engine_.has_input()) {
        if (key.check(FcitxKey_BackSpace)) {
            engine_.notify_idle_backspace();
            return;
        }
        if (!is_en) {
            std::string punc = chinese_punctuation(key.sym(), doubleQuoteOpen_, singleQuoteOpen_);
            if (!punc.empty()) {
                ic->commitString(punc);
                keyEvent.filterAndAccept();
                updateUI(ic);
                return;
            }
        }

        if ((key.sym() >= FcitxKey_a && key.sym() <= FcitxKey_z) ||
            (key.sym() >= FcitxKey_A && key.sym() <= FcitxKey_Z)) {
            selectedCandidate_ = 0;
            expanded_ = false;
            page_ = 0;
            engine_.handle_char(static_cast<char>(key.sym()));
            keyEvent.filterAndAccept();
            updateUI(ic);
        }
        return;
    }

    // Active composition
    if (key.check(FcitxKey_Escape)) {
        selectedCandidate_ = 0;
        expanded_ = false;
        page_ = 0;
        engine_.reset();
        keyEvent.filterAndAccept();
        updateUI(ic);
        return;
    }

    if (key.check(FcitxKey_BackSpace)) {
        selectedCandidate_ = 0;
        expanded_ = false;
        page_ = 0;
        engine_.handle_backspace();
        keyEvent.filterAndAccept();
        updateUI(ic);
        return;
    }

    auto snap = engine_.snapshot();
    const int total = static_cast<int>(snap.candidates.size());
    const int ps = expanded_ ? kExpandedPageSize : kCollapsedPageSize;
    const int total_pages = std::max(1, (total + ps - 1) / ps);
    if (page_ >= total_pages) page_ = total_pages - 1;
    const int page_start = page_ * ps;
    const int items_on_page = std::max(0, std::min(ps, total - page_start));

    // Paging: PageUp/PageDown or '-' / '=' (in Chinese mode, or '-'/'=' when expanded)
    if (key.sym() == FcitxKey_Page_Down || key.sym() == FcitxKey_KP_Page_Down ||
        ((!is_en || expanded_) && key.sym() == FcitxKey_equal)) {
        if (page_ + 1 < total_pages) {
            ++page_;
            selectedCandidate_ = 0;
        }
        keyEvent.filterAndAccept();
        updateUI(ic);
        return;
    }

    if (key.sym() == FcitxKey_Page_Up || key.sym() == FcitxKey_KP_Page_Up ||
        ((!is_en || expanded_) && key.sym() == FcitxKey_minus)) {
        if (page_ > 0) {
            --page_;
            selectedCandidate_ = 0;
        }
        keyEvent.filterAndAccept();
        updateUI(ic);
        return;
    }

    // 2D Arrow + Numpad Arrow navigation & Expand/Collapse
    if (key.sym() == FcitxKey_Left || key.sym() == FcitxKey_KP_Left) {
        if (items_on_page > 0) {
            if (selectedCandidate_ > 0) {
                --selectedCandidate_;
            } else if (page_ > 0) {
                --page_;
                int prev_items = std::min(ps, total - page_ * ps);
                selectedCandidate_ = std::max(0, prev_items - 1);
            } else {
                selectedCandidate_ = items_on_page - 1;
            }
            keyEvent.filterAndAccept();
            updateUI(ic);
        }
        return;
    }

    if (key.sym() == FcitxKey_Right || key.sym() == FcitxKey_KP_Right) {
        if (items_on_page > 0) {
            if (selectedCandidate_ + 1 < items_on_page) {
                ++selectedCandidate_;
            } else if (page_ + 1 < total_pages) {
                ++page_;
                selectedCandidate_ = 0;
            } else {
                selectedCandidate_ = 0;
            }
            keyEvent.filterAndAccept();
            updateUI(ic);
        }
        return;
    }

    if (key.sym() == FcitxKey_Down || key.sym() == FcitxKey_KP_Down) {
        if (!expanded_) {
            if (total > kCollapsedPageSize) {
                int global_idx = page_ * kCollapsedPageSize + selectedCandidate_;
                expanded_ = true;
                page_ = global_idx / kExpandedPageSize;
                selectedCandidate_ = global_idx % kExpandedPageSize;
                keyEvent.filterAndAccept();
                updateUI(ic);
                return;
            }
            if (items_on_page > 0) {
                selectedCandidate_ = (selectedCandidate_ + 1) % items_on_page;
                keyEvent.filterAndAccept();
                updateUI(ic);
            }
            return;
        }
        // Expanded 5x5 grid: move down a row
        if (selectedCandidate_ + kGridCols < items_on_page) {
            selectedCandidate_ += kGridCols;
        } else if (page_ + 1 < total_pages) {
            int col = selectedCandidate_ % kGridCols;
            ++page_;
            int next_items = std::min(kExpandedPageSize, total - page_ * kExpandedPageSize);
            selectedCandidate_ = std::min(col, std::max(0, next_items - 1));
        }
        keyEvent.filterAndAccept();
        updateUI(ic);
        return;
    }

    if (key.sym() == FcitxKey_Up || key.sym() == FcitxKey_KP_Up) {
        if (!expanded_) {
            if (items_on_page > 0) {
                selectedCandidate_ = (selectedCandidate_ - 1 + items_on_page) % items_on_page;
                keyEvent.filterAndAccept();
                updateUI(ic);
            }
            return;
        }
        // Expanded 5x5 grid: move up a row, or collapse if on row 0
        if (selectedCandidate_ >= kGridCols) {
            selectedCandidate_ -= kGridCols;
        } else if (page_ > 0) {
            int col = selectedCandidate_ % kGridCols;
            --page_;
            int prev_items = std::min(kExpandedPageSize, total - page_ * kExpandedPageSize);
            int target = (kGridRows - 1) * kGridCols + col;
            selectedCandidate_ = std::min(target, std::max(0, prev_items - 1));
        } else {
            int global_idx = page_ * kExpandedPageSize + selectedCandidate_;
            expanded_ = false;
            page_ = global_idx / kCollapsedPageSize;
            selectedCandidate_ = global_idx % kCollapsedPageSize;
        }
        keyEvent.filterAndAccept();
        updateUI(ic);
        return;
    }

    if (key.check(FcitxKey_Tab)) {
        selectedCandidate_ = 0;
        expanded_ = false;
        page_ = 0;
        if (engine_.handle_tab(false)) {
            keyEvent.filterAndAccept();
            updateUI(ic);
        }
        return;
    }

    if (key.check(FcitxKey_ISO_Left_Tab) ||
        (key.sym() == FcitxKey_Tab && key.states().test(fcitx::KeyState::Shift))) {
        selectedCandidate_ = 0;
        expanded_ = false;
        page_ = 0;
        if (engine_.handle_tab(true)) {
            keyEvent.filterAndAccept();
            updateUI(ic);
        }
        return;
    }

    if (key.check(FcitxKey_space)) {
        size_t global_idx = static_cast<size_t>(page_ * ps + selectedCandidate_);
        std::string committed;
        if (global_idx < snap.candidates.size()) {
            committed = engine_.pick_candidate(global_idx);
        } else {
            committed = engine_.handle_space();
        }
        if (!committed.empty()) ic->commitString(committed);
        selectedCandidate_ = 0;
        expanded_ = false;
        page_ = 0;
        keyEvent.filterAndAccept();
        updateUI(ic);
        return;
    }

    if (key.check(FcitxKey_Return) || key.check(FcitxKey_KP_Enter)) {
        selectedCandidate_ = 0;
        expanded_ = false;
        page_ = 0;
        std::string committed = engine_.handle_enter();
        if (!committed.empty()) ic->commitString(committed);
        keyEvent.filterAndAccept();
        updateUI(ic);
        return;
    }

    int digit = 0;
    if (key.sym() >= FcitxKey_1 && key.sym() <= FcitxKey_9) {
        digit = static_cast<int>(key.sym() - FcitxKey_0);
    } else if (key.sym() >= FcitxKey_KP_1 && key.sym() <= FcitxKey_KP_9) {
        digit = static_cast<int>(key.sym() - FcitxKey_KP_0);
    }
    if (digit > 0) {
        int local_idx = digit - 1;
        if (expanded_) {
            if (digit > kGridCols) {
                keyEvent.filterAndAccept();
                return;
            }
            int cur_row = selectedCandidate_ / kGridCols;
            local_idx = cur_row * kGridCols + (digit - 1);
        }
        size_t global_idx = static_cast<size_t>(page_ * ps + local_idx);
        if (local_idx < items_on_page && global_idx < snap.candidates.size()) {
            std::string committed = engine_.pick_candidate(global_idx);
            if (!committed.empty()) ic->commitString(committed);
            selectedCandidate_ = 0;
            expanded_ = false;
            page_ = 0;
            keyEvent.filterAndAccept();
            updateUI(ic);
            return;
        }
    }

    // Letters (and scheme-specific delimiters / English apostrophe & hyphen)
    if ((key.sym() >= FcitxKey_a && key.sym() <= FcitxKey_z) ||
        (key.sym() >= FcitxKey_A && key.sym() <= FcitxKey_Z) ||
        (is_en && (key.sym() == FcitxKey_apostrophe || key.sym() == FcitxKey_minus)) ||
        (!is_en && key.sym() == FcitxKey_apostrophe) ||
        (!is_en && key.sym() == FcitxKey_semicolon &&
         engine_.scheme() == PinyinScheme::MSPY)) {
        selectedCandidate_ = 0;
        expanded_ = false;
        page_ = 0;
        if (engine_.handle_char(static_cast<char>(key.sym()))) {
            keyEvent.filterAndAccept();
            updateUI(ic);
            return;
        }
    }

    // Punctuation while composing
    if (!is_en) {
        std::string punc = chinese_punctuation(key.sym(), doubleQuoteOpen_, singleQuoteOpen_);
        if (!punc.empty()) {
            selectedCandidate_ = 0;
            expanded_ = false;
            page_ = 0;
            std::string committed = engine_.handle_space();
            if (!committed.empty()) ic->commitString(committed);
            ic->commitString(punc);
            keyEvent.filterAndAccept();
            updateUI(ic);
            return;
        }
    } else {
        char ep = english_punctuation(key.sym());
        if (ep != 0) {
            selectedCandidate_ = 0;
            expanded_ = false;
            page_ = 0;
            std::string committed = engine_.handle_english_punctuation(ep);
            if (!committed.empty()) ic->commitString(committed);
            keyEvent.filterAndAccept();
            updateUI(ic);
            return;
        }
    }
}

void SunmaoFcitx5Engine::updateUI(fcitx::InputContext* ic, bool showModeToast) {
    auto& panel = ic->inputPanel();
    panel.reset();

    auto snap = engine_.snapshot();
    const bool is_en = (snap.mode == InputMode::English);
    const bool active = engine_.has_input();

    const int total = static_cast<int>(snap.candidates.size());
    const int ps = expanded_ ? kExpandedPageSize : kCollapsedPageSize;
    const int total_pages = std::max(1, (total + ps - 1) / ps);
    if (page_ >= total_pages) page_ = total_pages - 1;
    if (page_ < 0) page_ = 0;
    const int page_start = page_ * ps;
    const int items_on_page = std::max(0, std::min(ps, total - page_start));
    if (selectedCandidate_ >= items_on_page) selectedCandidate_ = 0;

    if (active) {
        fcitx::Text preedit;
        if (!is_en && !snap.blocks.empty()) {
            for (size_t i = 0; i < snap.blocks.size(); ++i) {
                const auto& blk = snap.blocks[i];
                fcitx::TextFormatFlags flags = fcitx::TextFormatFlag::Underline;
                if (static_cast<int>(i) == snap.focus_block) {
                    flags = fcitx::TextFormatFlag::HighLight;
                }
                preedit.append(blk.text, flags);
                if (config_.markUncertain.value() && blk.uncertain &&
                    static_cast<int>(i) != snap.focus_block) {
                    preedit.append("·", fcitx::TextFormatFlag::NoFlag);
                }
            }
        } else {
            preedit.append(snap.sentence.empty() ? snap.raw_input : snap.sentence,
                           fcitx::TextFormatFlag::Underline);
        }
        preedit.setCursor(static_cast<int>(preedit.textLength()));

        if (ic->capabilityFlags().test(fcitx::CapabilityFlag::Preedit)) {
            panel.setClientPreedit(preedit);
        } else {
            panel.setPreedit(preedit);
        }
    }

    // Send state to animated PyQt5 floating UI if running
    bool sent_to_animated_ui = false;
    if (uiSock_ >= 0 && !uiSockPath_.empty()) {
        std::ostringstream oss;
        auto rect = ic->cursorRect();
        oss << "{";
        oss << "\"visible\":" << ((active || showModeToast) ? "true" : "false") << ",";
        oss << "\"x\":" << rect.left() << ",\"y\":" << rect.top() << ",\"h\":" << rect.height() << ",";
        oss << "\"raw\":\"" << json_escape(snap.raw_input) << "\",";
        oss << "\"toast\":\"" << (showModeToast && !active ? (is_en ? "English" : "中文") : "") << "\",";
        oss << "\"focusBlock\":" << snap.focus_block << ",";
        oss << "\"expanded\":" << (expanded_ ? "true" : "false") << ",";
        oss << "\"cols\":" << kGridCols << ",";
        oss << "\"page\":" << (page_ + 1) << ",";
        oss << "\"totalPages\":" << total_pages << ",";
        oss << "\"totalCands\":" << total << ",";
        oss << "\"selected\":" << selectedCandidate_ << ",";
        oss << "\"candidates\":[";
        for (int i = 0; i < items_on_page; ++i) {
            if (i > 0) oss << ",";
            const auto& c = snap.candidates[page_start + i];
            oss << "{\"text\":\"" << json_escape(c.text) << "\","
                << "\"comment\":\"" << json_escape(c.comment) << "\"}";
        }
        oss << "]}";
        std::string payload = oss.str();

        sockaddr_un addr{};
        addr.sun_family = AF_UNIX;
        if (uiSockPath_.size() < sizeof(addr.sun_path)) {
            std::strncpy(addr.sun_path, uiSockPath_.c_str(), sizeof(addr.sun_path) - 1);
            ssize_t n = ::sendto(uiSock_, payload.data(), payload.size(), MSG_DONTWAIT,
                                 reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
            if (n == static_cast<ssize_t>(payload.size())) {
                sent_to_animated_ui = true;
            }
        }
    }

    if (!sent_to_animated_ui && (active || showModeToast)) {
        fcitx::Text auxUp;
        if (showModeToast && !active) {
            auxUp.append(is_en ? "English" : "中文");
        } else {
            auxUp.append(snap.raw_input);
            if (!is_en && snap.focus_block >= 0) {
                auxUp.append(" · Tab改词");
            }
        }
        panel.setAuxUp(auxUp);

        if (active && items_on_page > 0) {
            auto candList = std::make_unique<fcitx::CommonCandidateList>();
            candList->setPageSize(9);
            std::vector<std::string> labels;
            for (int i = 1; i <= 9; ++i) {
                labels.push_back(std::to_string(i) + " ");
            }
            candList->setLabels(labels);

            for (int i = 0; i < std::min(items_on_page, 9); ++i) {
                const auto& c = snap.candidates[page_start + i];
                candList->append<SunmaoCandidateWord>(
                    this, static_cast<size_t>(page_start + i), c.text, c.comment);
            }
            if (candList->totalSize() > 0 && selectedCandidate_ < 9) {
                candList->setGlobalCursorIndex(selectedCandidate_);
            }
            panel.setCandidateList(std::move(candList));
        }
    }

    ic->updatePreedit();
    ic->updateUserInterface(fcitx::UserInterfaceComponent::InputPanel);
}

}  // namespace sunmao

FCITX_ADDON_FACTORY(sunmao::SunmaoEngineFactory);
