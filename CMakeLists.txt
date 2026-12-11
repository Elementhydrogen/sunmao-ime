cmake_minimum_required(VERSION 3.16)
project(sunmao VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(SUNMAO_USE_LIBIME "Use libime for Chinese decoding" ON)

# Build ggml statically with native CPU optimizations (AVX2/FMA/F16C)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(GGML_NATIVE ON CACHE BOOL "" FORCE)
set(GGML_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GGML_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GGML_OPENMP ON CACHE BOOL "" FORCE)
add_subdirectory(third_party/ggml)

find_package(Fcitx5Core REQUIRED)
if(SUNMAO_USE_LIBIME)
    find_package(LibIMECore REQUIRED)
    find_package(LibIMEPinyin REQUIRED)
endif()
find_package(Threads REQUIRED)

add_library(sunmao_core STATIC
    src/core/pinyin_map.cc
    src/core/gpt2_tree_lm.cc
    src/core/english_lm.cc
    src/core/ime_decoder.cc
    src/core/beam_reranker.cc
    src/core/user_learner.cc
    src/core/sunmao_engine.cc
)
target_include_directories(sunmao_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src/core
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/ggml/include
)
target_link_libraries(sunmao_core PUBLIC
    ggml
    ggml-cpu
    Threads::Threads
)
if(SUNMAO_USE_LIBIME)
    target_compile_definitions(sunmao_core PUBLIC SUNMAO_USE_LIBIME=1)
    target_link_libraries(sunmao_core PUBLIC LibIME::Core LibIME::Pinyin)
endif()

# Fcitx5 Addon (sunmao.so)
add_library(sunmao MODULE
    src/fcitx5/sunmao_fcitx5.cc
)
set_target_properties(sunmao PROPERTIES PREFIX "")
target_link_libraries(sunmao PRIVATE
    sunmao_core
    Fcitx5::Core
)

# Interactive CLI & Benchmark
add_executable(sunmao-cli
    src/cli/sunmao_cli.cc
)
target_link_libraries(sunmao-cli PRIVATE sunmao_core)

# Tests
enable_testing()

add_executable(test_pinyin_map tests/test_pinyin_map.cc)
target_compile_definitions(test_pinyin_map PRIVATE SUNMAO_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(test_pinyin_map PRIVATE -UNDEBUG)
target_link_libraries(test_pinyin_map PRIVATE sunmao_core)
add_test(NAME test_pinyin_map COMMAND test_pinyin_map)

add_executable(test_gpt2_lm tests/test_gpt2_lm.cc)
target_compile_definitions(test_gpt2_lm PRIVATE SUNMAO_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(test_gpt2_lm PRIVATE -UNDEBUG)
target_link_libraries(test_gpt2_lm PRIVATE sunmao_core)
add_test(NAME test_gpt2_lm COMMAND test_gpt2_lm)

add_executable(test_engine tests/test_engine.cc)
target_compile_definitions(test_engine PRIVATE SUNMAO_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(test_engine PRIVATE -UNDEBUG)
target_link_libraries(test_engine PRIVATE sunmao_core)
add_test(NAME test_engine COMMAND test_engine)

add_executable(test_english_lm tests/test_english_lm.cc)
target_compile_definitions(test_english_lm PRIVATE SUNMAO_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(test_english_lm PRIVATE -UNDEBUG)
target_link_libraries(test_english_lm PRIVATE sunmao_core)
add_test(NAME test_english_lm COMMAND test_english_lm)
