cmake_minimum_required(VERSION 3.22.1)
project(sunmao_android LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

get_filename_component(SUNMAO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../../../.." ABSOLUTE)

set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(GGML_NATIVE OFF CACHE BOOL "" FORCE)
set(GGML_OPENMP OFF CACHE BOOL "" FORCE)
set(GGML_LLAMAFILE OFF CACHE BOOL "" FORCE)
set(GGML_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GGML_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
add_subdirectory("${SUNMAO_ROOT}/third_party/ggml" "${CMAKE_CURRENT_BINARY_DIR}/ggml")

add_library(sunmao_core_android STATIC
    "${SUNMAO_ROOT}/src/core/pinyin_map.cc"
    "${SUNMAO_ROOT}/src/core/gpt2_tree_lm.cc"
    "${SUNMAO_ROOT}/src/core/english_lm.cc"
    "${SUNMAO_ROOT}/src/core/ime_decoder.cc"
    "${SUNMAO_ROOT}/src/core/beam_reranker.cc"
    "${SUNMAO_ROOT}/src/core/user_learner.cc"
    "${SUNMAO_ROOT}/src/core/sunmao_engine.cc"
)
target_include_directories(sunmao_core_android PUBLIC
    "${SUNMAO_ROOT}/src/core"
    "${SUNMAO_ROOT}/third_party/ggml/include"
)
target_link_libraries(sunmao_core_android PUBLIC
    ggml
    ggml-cpu
)

add_library(sunmao_android SHARED
    sunmao_jni.cpp
)
target_link_libraries(sunmao_android PRIVATE
    sunmao_core_android
    log
)
