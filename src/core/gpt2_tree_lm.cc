#include "gpt2_tree_lm.h"

#include <ggml-alloc.h>
#include <ggml-backend.h>
#include <ggml-cpu.h>
#include <ggml.h>
#include <gguf.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <stdexcept>

namespace sunmao {

namespace {

inline float logsumexp(const float* v, int n) {
    float mx = -std::numeric_limits<float>::infinity();
    for (int i = 0; i < n; ++i) {
        if (v[i] > mx) mx = v[i];
    }
    double sum = 0.0;
    for (int i = 0; i < n; ++i) {
        sum += std::exp(static_cast<double>(v[i] - mx));
    }
    return mx + static_cast<float>(std::log(sum));
}

}  // namespace

Gpt2TreeLM::~Gpt2TreeLM() {
    if (galloc_) ggml_gallocr_free(galloc_);
    if (kbuf_) ggml_backend_buffer_free(kbuf_);
    if (wbuf_) ggml_backend_buffer_free(wbuf_);
    if (kctx_) ggml_free(kctx_);
    if (wctx_) ggml_free(wctx_);
    if (be_) ggml_backend_free(be_);
}

bool Gpt2TreeLM::load(const std::string& model_path, int threads, int cap) {
    if (loaded_ || threads <= 0 || cap <= 0) return false;

#ifdef _WIN32
    _putenv_s("KMP_BLOCKTIME", "5");
#else
    setenv("KMP_BLOCKTIME", "5", 0);
#endif
    cap_ = cap;

    be_ = ggml_backend_cpu_init();
    if (!be_) return false;
    ggml_backend_cpu_set_n_threads(be_, threads);

    ggml_context* meta = nullptr;
    gguf_init_params gp{true, &meta};
    gguf_context* g = gguf_init_from_file(model_path.c_str(), gp);
    if (!g || !meta) {
        if (g) gguf_free(g);
        if (meta) ggml_free(meta);
        return false;
    }

    auto u32 = [&](const char* k, int fallback = 0) -> int {
        int64_t id = gguf_find_key(g, k);
        if (id < 0) return fallback;
        auto tp = gguf_get_kv_type(g, id);
        if (tp == GGUF_TYPE_UINT32) return static_cast<int>(gguf_get_val_u32(g, id));
        if (tp == GGUF_TYPE_INT32) return gguf_get_val_i32(g, id);
        return fallback;
    };
    auto f32 = [&](const char* k, float fallback) -> float {
        int64_t id = gguf_find_key(g, k);
        return id < 0 ? fallback : gguf_get_val_f32(g, id);
    };

    int64_t ak = gguf_find_key(g, "general.architecture");
    std::string arch = ak < 0 ? "" : gguf_get_val_str(g, ak);
    if (arch != "gpt2") {
        gguf_free(g);
        ggml_free(meta);
        return false;
    }

    L_ = u32("gpt2.block_count");
    D_ = u32("gpt2.embedding_length");
    NH_ = u32("gpt2.attention.head_count");
    ln_eps_ = f32("gpt2.attention.layer_norm_epsilon", 1e-5f);
    bos_id_ = u32("tokenizer.ggml.bos_token_id", 101);
    eos_id_ = u32("tokenizer.ggml.eos_token_id", 102);

    if (L_ <= 0 || D_ <= 0 || NH_ <= 0 || D_ % NH_ != 0) {
        gguf_free(g);
        ggml_free(meta);
        return false;
    }
    HD_ = D_ / NH_;

    int64_t tk = gguf_find_key(g, "tokenizer.ggml.tokens");
    if (tk < 0) {
        gguf_free(g);
        ggml_free(meta);
        return false;
    }
    size_t n_tok = gguf_get_arr_n(g, tk);
    tokens_.clear();
    tokens_.reserve(n_tok);
    tok_to_id_.clear();
    tok_to_id_.reserve(n_tok);
    for (size_t i = 0; i < n_tok; ++i) {
        std::string s = gguf_get_arr_str(g, tk, i);
        tokens_.push_back(s);
        tok_to_id_[s] = static_cast<int>(i);
    }
    if (auto it = tok_to_id_.find("[UNK]"); it != tok_to_id_.end()) {
        unk_id_ = it->second;
    }

    ggml_tensor* embd_meta = ggml_get_tensor(meta, "token_embd.weight");
    ggml_tensor* pos_meta = ggml_get_tensor(meta, "position_embd.weight");
    if (!embd_meta || !pos_meta) {
        gguf_free(g);
        ggml_free(meta);
        return false;
    }
    V_ = static_cast<int>(embd_meta->ne[1]);
    npos_ = static_cast<int>(pos_meta->ne[1]);
    if (static_cast<int>(tokens_.size()) != V_) {
        gguf_free(g);
        ggml_free(meta);
        return false;
    }

    int64_t nt = gguf_get_n_tensors(g);
    ggml_init_params ip{ggml_tensor_overhead() * static_cast<size_t>(nt + 8), nullptr, true};
    wctx_ = ggml_init(ip);
    for (int64_t i = 0; i < nt; ++i) {
        const char* name = gguf_get_tensor_name(g, i);
        ggml_tensor* src = ggml_get_tensor(meta, name);
        ggml_tensor* t = ggml_dup_tensor(wctx_, src);
        ggml_set_name(t, name);
    }

    wbuf_ = ggml_backend_alloc_ctx_tensors(wctx_, be_);
    if (!wbuf_) {
        gguf_free(g);
        ggml_free(meta);
        return false;
    }

    FILE* fp = fopen(model_path.c_str(), "rb");
    if (!fp) {
        gguf_free(g);
        ggml_free(meta);
        return false;
    }

    size_t data_off = gguf_get_data_offset(g);
    std::vector<uint8_t> tmp;
    for (int64_t i = 0; i < nt; ++i) {
        const char* name = gguf_get_tensor_name(g, i);
        ggml_tensor* t = ggml_get_tensor(wctx_, name);
        if (!t) continue;
        size_t sz = ggml_nbytes(t);
        tmp.resize(sz);
        if (fseek(fp, static_cast<long>(data_off + gguf_get_tensor_offset(g, i)), SEEK_SET) != 0 ||
            fread(tmp.data(), 1, sz, fp) != sz) {
            fclose(fp);
            gguf_free(g);
            ggml_free(meta);
            return false;
        }
        ggml_backend_tensor_set(t, tmp.data(), 0, sz);
    }
    fclose(fp);

    wte_ = ggml_get_tensor(wctx_, "token_embd.weight");
    wpe_ = ggml_get_tensor(wctx_, "position_embd.weight");
    output_norm_ = ggml_get_tensor(wctx_, "output_norm.weight");
    output_bias_ = ggml_get_tensor(wctx_, "output_norm.bias");
    out_ = ggml_get_tensor(wctx_, "output.weight");
    if (!out_) out_ = wte_;
    out_bias_ = ggml_get_tensor(wctx_, "output.bias");

    if (!wte_ || !wpe_ || !output_norm_ || !output_bias_ || !out_) {
        gguf_free(g);
        ggml_free(meta);
        return false;
    }

    // Keep host copy of `out_` for fast single-token dot product when not in lg_cache_
    out_type_ = static_cast<int>(out_->type);
    raw_out_row_bytes_ = out_->nb[1];
    raw_out_bytes_.resize(ggml_nbytes(out_));
    ggml_backend_tensor_get(out_, raw_out_bytes_.data(), 0, raw_out_bytes_.size());

    layers_.resize(L_);
    char buf[128];
    for (int l = 0; l < L_; ++l) {
        auto get_l = [&](const char* suf) -> ggml_tensor* {
            snprintf(buf, sizeof(buf), "blk.%d.%s", l, suf);
            return ggml_get_tensor(wctx_, buf);
        };
        auto& w = layers_[l];
        w.attn_norm = get_l("attn_norm.weight");
        w.attn_bias = get_l("attn_norm.bias");
        w.qkv = get_l("attn_qkv.weight");
        w.qkv_bias = get_l("attn_qkv.bias");
        w.attn_out = get_l("attn_output.weight");
        w.attn_out_bias = get_l("attn_output.bias");
        w.ffn_norm = get_l("ffn_norm.weight");
        w.ffn_bias = get_l("ffn_norm.bias");
        w.up = get_l("ffn_up.weight");
        w.up_bias = get_l("ffn_up.bias");
        w.down = get_l("ffn_down.weight");
        w.down_bias = get_l("ffn_down.bias");

        if (!w.attn_norm || !w.attn_bias || !w.qkv || !w.qkv_bias ||
            !w.attn_out || !w.attn_out_bias || !w.ffn_norm || !w.ffn_bias ||
            !w.up || !w.up_bias || !w.down || !w.down_bias) {
            gguf_free(g);
            ggml_free(meta);
            return false;
        }
    }

    gguf_free(g);
    ggml_free(meta);

    // Allocate KV cache
    ggml_init_params kp{ggml_tensor_overhead() * static_cast<size_t>(2 * L_ + 4), nullptr, true};
    kctx_ = ggml_init(kp);
    kc_.assign(L_, nullptr);
    vc_.assign(L_, nullptr);
    for (int l = 0; l < L_; ++l) {
        kc_[l] = ggml_new_tensor_2d(kctx_, GGML_TYPE_F16, D_, cap_);
        vc_[l] = ggml_new_tensor_2d(kctx_, GGML_TYPE_F16, D_, cap_);
    }
    kbuf_ = ggml_backend_alloc_ctx_tensors(kctx_, be_);
    if (!kbuf_) return false;

    galloc_ = ggml_gallocr_new(ggml_backend_get_default_buffer_type(be_));
    meta_.resize(ggml_tensor_overhead() * (2048 + static_cast<size_t>(L_) * 64) +
                 ggml_graph_overhead_custom(8192, false));

    nodes_.reserve(cap_);
    tv_.reserve(cap_);
    pv_.reserve(cap_);
    mh_.reserve(static_cast<size_t>(cap_) * 64);

    loaded_ = true;
    // Initialize with BOS token as default context root
    set_context("");
    return true;
}

int Gpt2TreeLM::vocab_token_id(const std::string& tok) const {
    auto it = tok_to_id_.find(tok);
    return it != tok_to_id_.end() ? it->second : -1;
}

const std::string& Gpt2TreeLM::token_str(int id) const {
    static const std::string kEmpty;
    if (id < 0 || id >= static_cast<int>(tokens_.size())) return kEmpty;
    return tokens_[id];
}

std::vector<int> Gpt2TreeLM::tokenize(const std::string& utf8_text) const {
    std::vector<int> ids;
    size_t i = 0;
    while (i < utf8_text.size()) {
        unsigned char c = static_cast<unsigned char>(utf8_text[i]);
        size_t len = 1;
        if ((c & 0x80) == 0) len = 1;
        else if ((c & 0xE0) == 0xC0) len = 2;
        else if ((c & 0xF0) == 0xE0) len = 3;
        else if ((c & 0xF8) == 0xF0) len = 4;
        if (i + len > utf8_text.size()) len = utf8_text.size() - i;

        std::string ch = utf8_text.substr(i, len);
        int id = vocab_token_id(ch);
        if (id >= 0) {
            ids.push_back(id);
        } else if (c > 0x20) {
            ids.push_back(unk_id_);
        }
        i += len;
    }
    return ids;
}

void Gpt2TreeLM::clear_all_nodes() {
    nodes_.clear();
    done_ = 0;
    ctx_len_ = 0;
    lg_cache_n_ = 0;
}

void Gpt2TreeLM::set_context(const std::string& utf8_text) {
    if (!loaded_) return;
    set_context_ids(tokenize(utf8_text));
}

void Gpt2TreeLM::set_context_ids(const std::vector<int>& token_ids) {
    if (!loaded_) return;
    std::vector<int> new_ctx;
    new_ctx.push_back(bos_id_);
    // Keep at most last 64 context tokens so there's plenty of room in cap_ & npos_
    constexpr size_t kMaxCtx = 64;
    if (token_ids.size() > kMaxCtx) {
        new_ctx.insert(new_ctx.end(), token_ids.end() - kMaxCtx, token_ids.end());
    } else {
        new_ctx.insert(new_ctx.end(), token_ids.begin(), token_ids.end());
    }

    if (new_ctx == ctx_toks_ && ctx_len_ == static_cast<int>(new_ctx.size()) &&
        done_ >= ctx_len_) {
        return;
    }

    // Check common prefix with existing context
    int common = 0;
    while (common < ctx_len_ && common < static_cast<int>(new_ctx.size()) &&
           nodes_[common].tok == new_ctx[common]) {
        ++common;
    }

    truncate(common);
    int parent = common > 0 ? common - 1 : -1;
    for (size_t i = static_cast<size_t>(common); i < new_ctx.size(); ++i) {
        parent = add_node(parent, new_ctx[i]);
    }
    ctx_toks_ = std::move(new_ctx);
    ctx_len_ = static_cast<int>(nodes_.size());
    flush(true);
}

void Gpt2TreeLM::clear_candidates() {
    truncate(ctx_len_);
}

void Gpt2TreeLM::truncate(int keep) {
    if (keep < 0 || keep > static_cast<int>(nodes_.size())) return;
    // Remove children links pointing to nodes >= keep
    for (int i = 0; i < keep; ++i) {
        auto& ch = nodes_[i].children;
        for (auto it = ch.begin(); it != ch.end();) {
            if (it->second >= keep) it = ch.erase(it);
            else ++it;
        }
    }
    nodes_.resize(keep);
    if (done_ > keep) done_ = keep;
    if (lg_cache_n_ > 0 && keep < lg_cache_c0_ + lg_cache_n_) {
        lg_cache_n_ = 0;
    }
}

int Gpt2TreeLM::add_node(int parent_id, int tok_id) {
    if (!loaded_ || tok_id < 0 || tok_id >= V_) return -1;
    if (parent_id >= static_cast<int>(nodes_.size())) return -1;

    if (parent_id >= 0) {
        auto it = nodes_[parent_id].children.find(tok_id);
        if (it != nodes_[parent_id].children.end()) {
            return it->second;
        }
    } else if (!nodes_.empty() && nodes_[0].parent < 0 && nodes_[0].tok == tok_id) {
        return 0;
    }

    if (static_cast<int>(nodes_.size()) >= cap_) return -1;
    int pos = parent_id < 0 ? 0 : nodes_[parent_id].pos + 1;
    if (pos >= npos_) return -1;

    int id = static_cast<int>(nodes_.size());
    Node nd;
    nd.parent = parent_id;
    nd.pos = pos;
    nd.tok = tok_id;
    nodes_.push_back(std::move(nd));
    if (parent_id >= 0) {
        nodes_[parent_id].children[tok_id] = id;
    }
    return id;
}

void Gpt2TreeLM::flush(bool only_last_logits) {
    if (!loaded_) return;
    const int c0 = done_;
    const int n = static_cast<int>(nodes_.size()) - c0;
    const int nkv = static_cast<int>(nodes_.size());
    if (n <= 0) return;

    ggml_init_params cp{meta_.size(), meta_.data(), true};
    ggml_context* ctx = ggml_init(cp);
    ggml_cgraph* gf = ggml_new_graph_custom(ctx, 8192, false);

    ggml_tensor* tok = ggml_new_tensor_1d(ctx, GGML_TYPE_I32, n);
    ggml_tensor* pos = ggml_new_tensor_1d(ctx, GGML_TYPE_I32, n);
    ggml_tensor* mask = ggml_new_tensor_2d(ctx, GGML_TYPE_F16, nkv, n);
    ggml_set_input(tok);
    ggml_set_input(pos);
    ggml_set_input(mask);

    ggml_tensor* x = ggml_get_rows(ctx, wte_, tok);
    x = ggml_add(ctx, x, ggml_get_rows(ctx, wpe_, pos));

    for (int l = 0; l < L_; ++l) {
        const auto& w = layers_[l];
        ggml_tensor* h = ggml_norm(ctx, x, ln_eps_);
        h = ggml_add(ctx, ggml_mul(ctx, h, w.attn_norm), w.attn_bias);
        ggml_tensor* qkv = ggml_add(ctx, ggml_mul_mat(ctx, w.qkv, h), w.qkv_bias);

        ggml_tensor* k = ggml_view_2d(ctx, qkv, D_, n, qkv->nb[1], static_cast<size_t>(D_) * sizeof(float));
        ggml_tensor* v = ggml_view_2d(ctx, qkv, D_, n, qkv->nb[1], static_cast<size_t>(2 * D_) * sizeof(float));

        ggml_build_forward_expand(
            gf, ggml_cpy(ctx, k, ggml_view_2d(ctx, kc_[l], D_, n, kc_[l]->nb[1], static_cast<size_t>(c0) * kc_[l]->nb[1])));
        ggml_build_forward_expand(
            gf, ggml_cpy(ctx, v, ggml_view_2d(ctx, vc_[l], D_, n, vc_[l]->nb[1], static_cast<size_t>(c0) * vc_[l]->nb[1])));

        ggml_tensor* q = ggml_permute(
            ctx, ggml_view_3d(ctx, qkv, HD_, NH_, n, static_cast<size_t>(HD_) * sizeof(float), qkv->nb[1], 0),
            0, 2, 1, 3);
        ggml_tensor* K = ggml_view_3d(ctx, kc_[l], HD_, nkv, NH_, kc_[l]->nb[1], static_cast<size_t>(HD_) * kc_[l]->nb[0], 0);
        ggml_tensor* Vv = ggml_view_3d(ctx, vc_[l], HD_, nkv, NH_, vc_[l]->nb[1], static_cast<size_t>(HD_) * vc_[l]->nb[0], 0);

        ggml_tensor* a = ggml_flash_attn_ext(ctx, q, K, Vv, mask, 1.0f / std::sqrt(static_cast<float>(HD_)), 0.0f, 0.0f);
        ggml_tensor* a_in = ggml_reshape_2d(ctx, a, D_, n);
        a = ggml_add(ctx, ggml_mul_mat(ctx, w.attn_out, a_in), w.attn_out_bias);
        x = ggml_add(ctx, x, a);

        h = ggml_norm(ctx, x, ln_eps_);
        h = ggml_add(ctx, ggml_mul(ctx, h, w.ffn_norm), w.ffn_bias);
        ggml_tensor* ff_in = ggml_gelu(ctx, ggml_add(ctx, ggml_mul_mat(ctx, w.up, h), w.up_bias));
        h = ggml_add(ctx, ggml_mul_mat(ctx, w.down, ff_in), w.down_bias);
        x = ggml_add(ctx, x, h);
    }

    x = ggml_norm(ctx, x, ln_eps_);
    x = ggml_add(ctx, ggml_mul(ctx, x, output_norm_), output_bias_);

    const bool last_only = only_last_logits && n > 1;
    const int n_out = last_only ? 1 : n;
    ggml_tensor* x_out = last_only
        ? ggml_cont(ctx, ggml_view_2d(ctx, x, D_, 1, x->nb[1], static_cast<size_t>(n - 1) * x->nb[1]))
        : x;
    ggml_tensor* logits = ggml_mul_mat(ctx, out_, x_out);
    if (out_bias_) logits = ggml_add(ctx, logits, out_bias_);

    ggml_set_output(x_out);
    ggml_set_output(logits);
    ggml_build_forward_expand(gf, x_out);
    ggml_build_forward_expand(gf, logits);

    if (!ggml_gallocr_alloc_graph(galloc_, gf)) {
        ggml_free(ctx);
        throw std::runtime_error("ggml_gallocr_alloc_graph failed");
    }

    tv_.resize(n);
    pv_.resize(n);
    mh_.resize(static_cast<size_t>(nkv) * n);
    const uint16_t neg_inf = ggml_fp32_to_fp16(-std::numeric_limits<float>::infinity());
    std::fill(mh_.begin(), mh_.end(), neg_inf);
    for (int r = 0; r < n; ++r) {
        tv_[r] = nodes_[c0 + r].tok;
        pv_[r] = nodes_[c0 + r].pos;
        for (int c = c0 + r; c >= 0; c = nodes_[c].parent) {
            mh_[static_cast<size_t>(r) * nkv + c] = 0;
        }
    }

    ggml_backend_tensor_set(tok, tv_.data(), 0, static_cast<size_t>(n) * sizeof(int32_t));
    ggml_backend_tensor_set(pos, pv_.data(), 0, static_cast<size_t>(n) * sizeof(int32_t));
    ggml_backend_tensor_set(mask, mh_.data(), 0, mh_.size() * sizeof(uint16_t));

    if (ggml_backend_graph_compute(be_, gf) != GGML_STATUS_SUCCESS) {
        ggml_free(ctx);
        throw std::runtime_error("ggml_backend_graph_compute failed");
    }

    // Copy hidden states and logits to host
    std::vector<float> hx(static_cast<size_t>(n_out) * D_);
    ggml_backend_tensor_get(x_out, hx.data(), 0, hx.size() * sizeof(float));

    lg_cache_.resize(static_cast<size_t>(n_out) * V_);
    ggml_backend_tensor_get(logits, lg_cache_.data(), 0, lg_cache_.size() * sizeof(float));

    const int out_start = last_only ? (c0 + n - 1) : c0;
    lg_cache_c0_ = out_start;
    lg_cache_n_ = n_out;

    for (int i = 0; i < n_out; ++i) {
        Node& nd = nodes_[out_start + i];
        nd.h.assign(hx.data() + static_cast<size_t>(i) * D_,
                    hx.data() + static_cast<size_t>(i + 1) * D_);
        nd.lse = logsumexp(lg_cache_.data() + static_cast<size_t>(i) * V_, V_);
    }

    done_ = nkv;
    ggml_free(ctx);
}

float Gpt2TreeLM::score_dot(const std::vector<float>& h, float lse, int tok) const {
    const uint8_t* row_ptr = raw_out_bytes_.data() + static_cast<size_t>(tok) * raw_out_row_bytes_;
    std::vector<float> w(D_);
    auto ttype = static_cast<ggml_type>(out_type_);
    if (ttype == GGML_TYPE_F32) {
        std::memcpy(w.data(), row_ptr, static_cast<size_t>(D_) * sizeof(float));
    } else {
        const auto* traits = ggml_get_type_traits(ttype);
        if (traits && traits->to_float) {
            traits->to_float(row_ptr, w.data(), D_);
        }
    }
    double dot = 0.0;
    for (int k = 0; k < D_; ++k) {
        dot += static_cast<double>(w[k]) * h[k];
    }
    return static_cast<float>(dot) - lse;
}

float Gpt2TreeLM::log_prob(int node_id, int tok_id) const {
    if (!loaded_ || node_id < 0 || node_id >= done_ || tok_id < 0 || tok_id >= V_) {
        return -100.0f;
    }
    if (lg_cache_n_ > 0 && node_id >= lg_cache_c0_ && node_id < lg_cache_c0_ + lg_cache_n_) {
        return lg_cache_[static_cast<size_t>(node_id - lg_cache_c0_) * V_ + tok_id] - nodes_[node_id].lse;
    }
    return score_dot(nodes_[node_id].h, nodes_[node_id].lse, tok_id);
}

std::vector<float> Gpt2TreeLM::log_probs(int node_id, const std::vector<int>& cand_toks) const {
    std::vector<float> out;
    out.reserve(cand_toks.size());
    for (int t : cand_toks) {
        out.push_back(log_prob(node_id, t));
    }
    return out;
}

}  // namespace sunmao
