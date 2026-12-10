cmake_minimum_required(VERSION 3.16)
project(sunmao-windows LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(SUNMAO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")

set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(GGML_STATIC ON CACHE BOOL "" FORCE)
set(GGML_NATIVE OFF CACHE BOOL "" FORCE)
set(GGML_OPENMP OFF CACHE BOOL "" FORCE)
set(GGML_AVX2 ON CACHE BOOL "" FORCE)
set(GGML_FMA ON CACHE BOOL "" FORCE)
set(GGML_F16C ON CACHE BOOL "" FORCE)
set(GGML_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GGML_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)

add_subdirectory("${SUNMAO_ROOT}/third_party/ggml" "${CMAKE_CURRENT_BINARY_DIR}/ggml")

add_library(sunmao_core_win STATIC
    "${SUNMAO_ROOT}/src/core/pinyin_map.cc"
    "${SUNMAO_ROOT}/src/core/gpt2_tree_lm.cc"
    "${SUNMAO_ROOT}/src/core/english_lm.cc"
    "${SUNMAO_ROOT}/src/core/ime_decoder.cc"
    "${SUNMAO_ROOT}/src/core/beam_reranker.cc"
    "${SUNMAO_ROOT}/src/core/user_learner.cc"
    "${SUNMAO_ROOT}/src/core/sunmao_engine.cc"
)

target_include_directories(sunmao_core_win PUBLIC
    "${SUNMAO_ROOT}/src"
    "${SUNMAO_ROOT}/third_party/ggml/include"
)

target_link_libraries(sunmao_core_win PUBLIC ggml ggml-base ggml-cpu)
target_compile_definitions(sunmao_core_win PUBLIC
    SUNMAO_DEFAULT_DATA_DIR="."
)

add_library(sunmao-engine SHARED
    "${CMAKE_CURRENT_SOURCE_DIR}/sunmao_c_api.cc"
)
target_compile_definitions(sunmao-engine PRIVATE SUNMAO_BUILD_DLL)
target_link_libraries(sunmao-engine PRIVATE sunmao_core_win)
set_target_properties(sunmao-engine PROPERTIES PREFIX "")

add_executable(sunmao-cli
    "${SUNMAO_ROOT}/src/cli/sunmao_cli.cc"
)
target_link_libraries(sunmao-cli PRIVATE sunmao_core_win)

if(MINGW)
    target_link_options(sunmao-engine PRIVATE -static -static-libgcc -static-libstdc++)
    target_link_options(sunmao-cli PRIVATE -static -static-libgcc -static-libstdc++)
endif()
