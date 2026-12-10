#include "sunmao_engine.h"

#include <jni.h>
#include <mutex>
#include <sstream>
#include <string>

namespace {

std::mutex g_mu;
sunmao::SunmaoEngine* g_engine = nullptr;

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

std::string snapshot_to_json(const sunmao::EngineSnapshot& snap, const std::string& committed = "") {
    std::ostringstream oss;
    oss << "{";
    oss << "\"mode\":" << (snap.mode == sunmao::InputMode::English ? 1 : 0) << ",";
    oss << "\"rawInput\":\"" << json_escape(snap.raw_input) << "\",";
    oss << "\"sentence\":\"" << json_escape(snap.sentence) << "\",";
    oss << "\"committed\":\"" << json_escape(committed) << "\",";
    oss << "\"focusBlock\":" << snap.focus_block << ",";
    oss << "\"lmReady\":" << (snap.lm_ready ? "true" : "false") << ",";
    oss << "\"enLmReady\":" << (snap.en_lm_ready ? "true" : "false") << ",";
    oss << "\"latencyMs\":" << snap.last_latency_ms << ",";
    oss << "\"blocks\":[";
    for (size_t i = 0; i < snap.blocks.size(); ++i) {
        if (i > 0) oss << ",";
        const auto& b = snap.blocks[i];
        oss << "{\"text\":\"" << json_escape(b.text) << "\","
            << "\"uncertain\":" << (b.uncertain ? "true" : "false") << "}";
    }
    oss << "],\"candidates\":[";
    for (size_t i = 0; i < snap.candidates.size() && i < 9; ++i) {
        if (i > 0) oss << ",";
        oss << "{\"text\":\"" << json_escape(snap.candidates[i].text) << "\","
            << "\"comment\":\"" << json_escape(snap.candidates[i].comment) << "\"}";
    }
    oss << "]}";
    return oss.str();
}

}  // namespace

extern "C" {

JNIEXPORT jboolean JNICALL
Java_com_sunmao_ime_SunmaoNative_init(JNIEnv* env, jclass, jstring modelDir, jint scheme, jint threads) {
    const char* dir_c = env->GetStringUTFChars(modelDir, nullptr);
    std::string dir(dir_c ? dir_c : "");
    env->ReleaseStringUTFChars(modelDir, dir_c);

    std::lock_guard<std::mutex> lk(g_mu);
    if (g_engine) {
        delete g_engine;
        g_engine = nullptr;
    }
    g_engine = new sunmao::SunmaoEngine();
    sunmao::EngineConfig cfg;
    cfg.model_dir = dir;
    cfg.scheme = static_cast<sunmao::PinyinScheme>(scheme);
    cfg.threads = threads > 0 ? threads : 4;
    cfg.beam_width = 12;
    return g_engine->init(cfg, true) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_sunmao_ime_SunmaoNative_setScheme(JNIEnv*, jclass, jint scheme) {
    std::lock_guard<std::mutex> lk(g_mu);
    if (g_engine) g_engine->set_scheme(static_cast<sunmao::PinyinScheme>(scheme));
}

JNIEXPORT jstring JNICALL
Java_com_sunmao_ime_SunmaoNative_toggleMode(JNIEnv* env, jclass) {
    std::lock_guard<std::mutex> lk(g_mu);
    if (!g_engine) return env->NewStringUTF("{}");
    g_engine->toggle_mode();
    return env->NewStringUTF(snapshot_to_json(g_engine->snapshot()).c_str());
}

JNIEXPORT jstring JNICALL
Java_com_sunmao_ime_SunmaoNative_handleChar(JNIEnv* env, jclass, jchar ch) {
    std::lock_guard<std::mutex> lk(g_mu);
    if (!g_engine) return env->NewStringUTF("{}");
    g_engine->handle_char(static_cast<char>(ch));
    return env->NewStringUTF(snapshot_to_json(g_engine->snapshot()).c_str());
}

JNIEXPORT jstring JNICALL
Java_com_sunmao_ime_SunmaoNative_handleBackspace(JNIEnv* env, jclass) {
    std::lock_guard<std::mutex> lk(g_mu);
    if (!g_engine) return env->NewStringUTF("{}");
    g_engine->handle_backspace();
    return env->NewStringUTF(snapshot_to_json(g_engine->snapshot()).c_str());
}

JNIEXPORT jstring JNICALL
Java_com_sunmao_ime_SunmaoNative_handleTab(JNIEnv* env, jclass, jboolean shift) {
    std::lock_guard<std::mutex> lk(g_mu);
    if (!g_engine) return env->NewStringUTF("{}");
    g_engine->handle_tab(shift == JNI_TRUE);
    return env->NewStringUTF(snapshot_to_json(g_engine->snapshot()).c_str());
}

JNIEXPORT jstring JNICALL
Java_com_sunmao_ime_SunmaoNative_pickCandidate(JNIEnv* env, jclass, jint index) {
    std::lock_guard<std::mutex> lk(g_mu);
    if (!g_engine) return env->NewStringUTF("{}");
    auto snap = g_engine->snapshot();
    std::string committed;
    if (g_engine->handle_digit(index + 1) && snap.focus_block < 0) {
        committed = g_engine->handle_space();
    }
    return env->NewStringUTF(snapshot_to_json(g_engine->snapshot(), committed).c_str());
}

JNIEXPORT jstring JNICALL
Java_com_sunmao_ime_SunmaoNative_handleSpace(JNIEnv* env, jclass) {
    std::lock_guard<std::mutex> lk(g_mu);
    if (!g_engine) return env->NewStringUTF("{}");
    std::string committed = g_engine->handle_space();
    return env->NewStringUTF(snapshot_to_json(g_engine->snapshot(), committed).c_str());
}

JNIEXPORT jstring JNICALL
Java_com_sunmao_ime_SunmaoNative_handleEnter(JNIEnv* env, jclass) {
    std::lock_guard<std::mutex> lk(g_mu);
    if (!g_engine) return env->NewStringUTF("{}");
    std::string committed = g_engine->handle_enter();
    return env->NewStringUTF(snapshot_to_json(g_engine->snapshot(), committed).c_str());
}

JNIEXPORT jstring JNICALL
Java_com_sunmao_ime_SunmaoNative_snapshot(JNIEnv* env, jclass) {
    std::lock_guard<std::mutex> lk(g_mu);
    if (!g_engine) return env->NewStringUTF("{}");
    return env->NewStringUTF(snapshot_to_json(g_engine->snapshot()).c_str());
}

JNIEXPORT void JNICALL
Java_com_sunmao_ime_SunmaoNative_reset(JNIEnv*, jclass) {
    std::lock_guard<std::mutex> lk(g_mu);
    if (g_engine) g_engine->reset();
}

}  // extern "C"
