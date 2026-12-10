#pragma once

#include <stddef.h>

#ifdef _WIN32
  #ifdef SUNMAO_BUILD_DLL
    #define SUNMAO_API __declspec(dllexport)
  #else
    #define SUNMAO_API __declspec(dllimport)
  #endif
#else
  #define SUNMAO_API __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef void* SunmaoHandle;

SUNMAO_API SunmaoHandle sunmao_create(void);
SUNMAO_API void sunmao_destroy(SunmaoHandle h);

SUNMAO_API int sunmao_init(SunmaoHandle h,
                           const char* model_dir,
                           const char* user_dict_path,
                           int scheme,
                           int beam_width,
                           int threads,
                           int repick,
                           int de_disambig,
                           int auto_learn);

SUNMAO_API int sunmao_handle_char(SunmaoHandle h, char ch);
SUNMAO_API int sunmao_handle_backspace(SunmaoHandle h);
SUNMAO_API int sunmao_handle_tab(SunmaoHandle h, int shift);
SUNMAO_API const char* sunmao_handle_space(SunmaoHandle h);
SUNMAO_API const char* sunmao_handle_enter(SunmaoHandle h);
SUNMAO_API const char* sunmao_pick_candidate(SunmaoHandle h, size_t index);
SUNMAO_API const char* sunmao_handle_english_punct(SunmaoHandle h, char punc);
SUNMAO_API void sunmao_reset(SunmaoHandle h);
SUNMAO_API void sunmao_clear_context(SunmaoHandle h);
SUNMAO_API void sunmao_toggle_mode(SunmaoHandle h);
SUNMAO_API int sunmao_get_mode(SunmaoHandle h);
SUNMAO_API void sunmao_set_scheme(SunmaoHandle h, int scheme);
SUNMAO_API void sunmao_set_config(SunmaoHandle h,
                                  int scheme,
                                  int beam_width,
                                  int repick,
                                  int de_disambig,
                                  int auto_learn);
SUNMAO_API void sunmao_notify_idle_backspace(SunmaoHandle h);
SUNMAO_API const char* sunmao_get_state_json(SunmaoHandle h);
SUNMAO_API void sunmao_free_string(const char* s);

#ifdef __cplusplus
}
#endif
