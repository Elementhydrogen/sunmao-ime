#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

struct ggml_backend;
struct ggml_backend_buffer;
struct ggml_context;
struct ggml_gallocr;
struct ggml_tensor;

namespace sunmao {

// Pure C++17 ggml GPT-2 inference engine with a prefix-tree KV cache.
// Every tree node is one token with one KV cache cell; each node attends only
// to its ancestor chain, so candidates sharing a prefix share computation.
class Gpt2TreeLM {
public:
    Gpt2TreeLM() = default;
    ~Gpt2TreeLM();

    Gpt2TreeLM(const Gpt2TreeLM&) = delete;
    Gpt2TreeLM& operator=(const Gpt2TreeLM&) = delete;

    // Loads a GPT-2 GGUF model (e.g. sunmao-model/gpt2.gguf).
    // `threads`: CPU threads for ggml backend (e.g. 4).
    // `cap`: maximum KV cache cells / tree nodes (default 2048).
    bool load(const std::string& model_path, int threads = 4, int cap = 2048);

    bool is_loaded() const { return loaded_; }
    int vocab_size() const { return V_; }
    int n_layer() const { return L_; }
    int d_model() const { return D_; }
    int n_head() const { return NH_; }
    int max_pos() const { return npos_; }
    int capacity() const { return cap_; }
    int size() const { return static_cast<int>(nodes_.size()); }
    int context_len() const { return ctx_len_; }
    int bos_token_id() const { return bos_id_; }
    int eos_token_id() const { return eos_id_; }

    // Token lookup helpers (character-level / token-level).
    int vocab_token_id(const std::string& tok) const;
    const std::string& token_str(int id) const;
    const std::vector<std::string>& tokens() const { return tokens_; }

    // Tokenizes UTF-8 Chinese/mixed text into token IDs (greedy/char-level).
    std::vector<int> tokenize(const std::string& utf8_text) const;

    // Sets committed left-context text. Evaluates context tokens at the root
    // of the prefix tree (reusing unchanged prefix if possible).
    void set_context(const std::string& utf8_text);

    // Sets committed left-context using pre-tokenized token IDs (e.g. BPE).
    void set_context_ids(const std::vector<int>& token_ids);

    // Resets the candidate subtree back to `context_len()`, preserving context KV cache.
    void clear_candidates();

    // Truncates tree to `keep` nodes (>= 0).
    void truncate(int keep);

    // Adds a child node `(parent_id, tok_id)` or returns existing child if already present.
    // `parent_id < 0` starts at root (not recommended if context is set; use `context_root()`).
    // Returns -1 if tree is full (`size() >= cap_`) or `pos >= npos_`.
    int add_node(int parent_id, int tok_id);

    // Returns the node ID of the last context token, or -1 if no context.
    int context_root() const { return ctx_len_ > 0 ? ctx_len_ - 1 : -1; }

    // Evaluates all newly added nodes since the last `flush()` in a single batched graph.
    void flush(bool only_last_logits = false);

    // Returns exact log p(tok_id | ancestors of node_id). `node_id` must be flushed.
    float log_prob(int node_id, int tok_id) const;

    // Batch helper: computes log_prob for each token in `cand_toks`.
    std::vector<float> log_probs(int node_id, const std::vector<int>& cand_toks) const;

private:
    struct LayerWeights {
        ggml_tensor* attn_norm = nullptr;
        ggml_tensor* attn_bias = nullptr;
        ggml_tensor* qkv = nullptr;
        ggml_tensor* qkv_bias = nullptr;
        ggml_tensor* attn_out = nullptr;
        ggml_tensor* attn_out_bias = nullptr;
        ggml_tensor* ffn_norm = nullptr;
        ggml_tensor* ffn_bias = nullptr;
        ggml_tensor* up = nullptr;
        ggml_tensor* up_bias = nullptr;
        ggml_tensor* down = nullptr;
        ggml_tensor* down_bias = nullptr;
    };

    struct Node {
        int parent = -1;
        int pos = 0;
        int tok = 0;
        float lse = 0.0f;
        std::vector<float> h;  // final hidden state [D_]
        std::unordered_map<int, int> children;  // tok -> child node_id
    };

    void clear_all_nodes();
    float score_dot(const std::vector<float>& h, float lse, int tok) const;

    bool loaded_ = false;
    int L_ = 0;
    int D_ = 0;
    int NH_ = 0;
    int HD_ = 0;
    int V_ = 0;
    int npos_ = 0;
    int cap_ = 2048;
    float ln_eps_ = 1e-5f;
    int bos_id_ = 101;
    int eos_id_ = 102;
    int unk_id_ = 100;

    std::vector<std::string> tokens_;
    std::unordered_map<std::string, int> tok_to_id_;

    ggml_backend* be_ = nullptr;
    ggml_context* wctx_ = nullptr;
    ggml_backend_buffer* wbuf_ = nullptr;
    ggml_context* kctx_ = nullptr;
    ggml_backend_buffer* kbuf_ = nullptr;
    ggml_gallocr* galloc_ = nullptr;

    ggml_tensor* wte_ = nullptr;
    ggml_tensor* wpe_ = nullptr;
    ggml_tensor* output_norm_ = nullptr;
    ggml_tensor* output_bias_ = nullptr;
    ggml_tensor* out_ = nullptr;
    ggml_tensor* out_bias_ = nullptr;
    std::vector<LayerWeights> layers_;

    // Host copy of token_embd / out weight for fast single-token dot product when not in lg_cache_
    std::vector<uint8_t> raw_out_bytes_;
    size_t raw_out_row_bytes_ = 0;
    int out_type_ = 0;  // ggml_type

    // KV cache tensors: [D_, cap_] per layer (F16)
    std::vector<ggml_tensor*> kc_;
    std::vector<ggml_tensor*> vc_;

    // Tree state
    std::vector<Node> nodes_;
    int done_ = 0;
    int ctx_len_ = 0;
    std::vector<int> ctx_toks_;

    // Scratch buffers for graph building
    std::vector<uint8_t> meta_;
    std::vector<int32_t> tv_;
    std::vector<int32_t> pv_;
    std::vector<uint16_t> mh_;

    // Cache of logits from most recent flush()
    int lg_cache_c0_ = 0;
    int lg_cache_n_ = 0;
    std::vector<float> lg_cache_;
};

}  // namespace sunmao
