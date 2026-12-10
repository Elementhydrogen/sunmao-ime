#include "sunmao_c_api.h"

#include "../src/core/sunmao_engine.h"

#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>

namespace {

struct SunmaoCtx {
    sunmao::SunmaoEngine engine;
    sunmao::EngineConfig cfg;
};

char* dup_cstr(const std::string& s) {
    char* p = static_cast<char*>(std::malloc(s.size() + 1));
    if (p) {
        std::memcpy(p, s.data(), s.size());
        p[s.size()] = '\0';
    }
    return p;
}

std::string json_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
        }
    }
    return out;
}

sunmao::PinyinScheme to_scheme(int v) {
    switch (v) {
        case 1: return sunmao::PinyinScheme::Ziranma;
        case 2: return sunmao::PinyinScheme::Flypy;
        case 3: return sunmao::PinyinScheme::MSPY;
        case 4: return sunmao::PinyinScheme::Sogou;
        default: return sunmao::PinyinScheme::FullPinyin;
    }
}

}  // namespace

extern "C" {

SunmaoHandle sunmao_create(void) {
    return new SunmaoCtx();
}

void sunmao_destroy(SunmaoHandle h) {
    delete static_cast<SunmaoCtx*>(h);
}

int sunmao_init(SunmaoHandle h,
                const char* model_dir,
                const char* user_dict_path,
                int scheme,
                int beam_width,
                int threads,
                int repick,
                int de_disambig,
                int auto_learn) {
    if (!h) return 0;
    auto* ctx = static_cast<SunmaoCtx*>(h);
    ctx->cfg.model_dir = model_dir ? model_dir : "";
    ctx->cfg.user_dict_path = user_dict_path ? user_dict_path : "";
    ctx->cfg.scheme = to_scheme(scheme);
    ctx->cfg.beam_width = beam_width > 0 ? beam_width : 16;
    ctx->cfg.threads = threads > 0 ? threads : 4;
    ctx->cfg.repick = repick != 0;
    ctx->cfg.de_disambig = de_disambig != 0;
    ctx->cfg.auto_learn = auto_learn != 0;
    return ctx->engine.init(ctx->cfg, false) ? 1 : 0;
}

int sunmao_handle_char(SunmaoHandle h, char ch) {
    if (!h) return 0;
    return static_cast<SunmaoCtx*>(h)->engine.handle_char(ch) ? 1 : 0;
}

int sunmao_handle_backspace(SunmaoHandle h) {
    if (!h) return 0;
    return static_cast<SunmaoCtx*>(h)->engine.handle_backspace() ? 1 : 0;
}

int sunmao_handle_tab(SunmaoHandle h, int shift) {
    if (!h) return 0;
    return static_cast<SunmaoCtx*>(h)->engine.handle_tab(shift != 0) ? 1 : 0;
}

const char* sunmao_handle_space(SunmaoHandle h) {
    if (!h) return dup_cstr("");
    return dup_cstr(static_cast<SunmaoCtx*>(h)->engine.handle_space());
}

const char* sunmao_handle_enter(SunmaoHandle h) {
    if (!h) return dup_cstr("");
    return dup_cstr(static_cast<SunmaoCtx*>(h)->engine.handle_enter());
}

const char* sunmao_pick_candidate(SunmaoHandle h, size_t index) {
    if (!h) return dup_cstr("");
    return dup_cstr(static_cast<SunmaoCtx*>(h)->engine.pick_candidate(index));
}

const char* sunmao_handle_english_punct(SunmaoHandle h, char punc) {
    if (!h) return dup_cstr("");
    return dup_cstr(static_cast<SunmaoCtx*>(h)->engine.handle_english_punctuation(punc));
}

void sunmao_reset(SunmaoHandle h) {
    if (h) static_cast<SunmaoCtx*>(h)->engine.reset();
}

void sunmao_clear_context(SunmaoHandle h) {
    if (h) static_cast<SunmaoCtx*>(h)->engine.clear_context();
}

void sunmao_toggle_mode(SunmaoHandle h) {
    if (h) static_cast<SunmaoCtx*>(h)->engine.toggle_mode();
}

int sunmao_get_mode(SunmaoHandle h) {
    if (!h) return 0;
    return static_cast<SunmaoCtx*>(h)->engine.mode() == sunmao::InputMode::English ? 1 : 0;
}

void sunmao_set_scheme(SunmaoHandle h, int scheme) {
    if (!h) return;
    auto* ctx = static_cast<SunmaoCtx*>(h);
    ctx->cfg.scheme = to_scheme(scheme);
    ctx->engine.set_scheme(ctx->cfg.scheme);
}

void sunmao_set_config(SunmaoHandle h,
                       int scheme,
                       int beam_width,
                       int repick,
                       int de_disambig,
                       int auto_learn) {
    if (!h) return;
    auto* ctx = static_cast<SunmaoCtx*>(h);
    ctx->cfg.scheme = to_scheme(scheme);
    ctx->cfg.beam_width = beam_width > 0 ? beam_width : 16;
    ctx->cfg.repick = repick != 0;
    ctx->cfg.de_disambig = de_disambig != 0;
    ctx->cfg.auto_learn = auto_learn != 0;
    ctx->engine.update_config(ctx->cfg);
}

void sunmao_notify_idle_backspace(SunmaoHandle h) {
    if (h) static_cast<SunmaoCtx*>(h)->engine.notify_idle_backspace();
}

const char* sunmao_get_state_json(SunmaoHandle h) {
    if (!h) return dup_cstr("{}");
    auto snap = static_cast<SunmaoCtx*>(h)->engine.snapshot();
    std::ostringstream oss;
    oss << "{"
        << "\"mode\":\"" << (snap.mode == sunmao::InputMode::English ? "en" : "zh") << "\","
        << "\"raw\":\"" << json_escape(snap.raw_input) << "\","
        << "\"sentence\":\"" << json_escape(snap.sentence) << "\","
        << "\"focusBlock\":" << snap.focus_block << ","
        << "\"latencyMs\":" << snap.last_latency_ms << ","
        << "\"candidates\":[";
    for (size_t i = 0; i < snap.candidates.size(); ++i) {
        if (i > 0) oss << ",";
        oss << "{\"text\":\"" << json_escape(snap.candidates[i].text) << "\","
            << "\"comment\":\"" << json_escape(snap.candidates[i].comment) << "\"}";
    }
    oss << "]}";
    return dup_cstr(oss.str());
}

void sunmao_free_string(const char* s) {
    std::free(const_cast<char*>(s));
}

}  // extern "C"
