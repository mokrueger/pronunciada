// wasm/pronunciada-wasm-main.cc
//
// Copyright (c)  2026  Moglearn
//
// The functions the browser calls. They wrap the C API so that JavaScript
// passes and receives only numbers and strings: the result comes back as one
// JSON string, and no struct layout is shared with JavaScript.

#include <cstdlib>
#include <cstring>
#include <exception>
#include <memory>
#include <string>
#include <vector>

#include "pronunciada/c-api/c-api.h"
#include "pronunciada/csrc/pronunciation-scorer.h"

namespace {

char *CopyOut(const std::string &s) {
  char *out = static_cast<char *>(malloc(s.size() + 1));
  if (!out) return nullptr;  // out of memory: the page reports it
  memcpy(out, s.c_str(), s.size() + 1);
  return out;
}

// The threaded page: the speech model runs in onnxruntime-web (threads), the
// rest here. One recording at a time: Prepare, then for each planned run
// SetOutput for log_probs and each layer, then Finish.
struct External {
  std::unique_ptr<pronunciada::PronunciationScorer> scorer;
  pronunciada::Target target;
  pronunciada::PronunciationScorer::Prepared prepared;
  std::vector<pronunciada::ModelOutput> outputs;
  std::string error;
};

}  // namespace

extern "C" {

// model, bundle: paths in the Emscripten file system (the preloaded assets).
// Returns 0 when the files cannot be loaded.
const PronunciadaScorer *PronunciadaWasmCreate(const char *model,
                                               const char *bundle,
                                               int32_t num_threads) {
  PronunciadaScorerConfig config;
  memset(&config, 0, sizeof(config));
  config.model = model;
  config.bundle = bundle;
  config.num_threads = num_threads;
  return PronunciadaCreateScorer(&config);
}

// The model and the language file from memory (copied by the library; the
// caller frees its buffers afterwards).
const PronunciadaScorer *PronunciadaWasmCreateFromBuffers(const void *model,
                                                          uint32_t model_size,
                                                          const void *bundle,
                                                          uint32_t bundle_size,
                                                          int32_t num_threads) {
  PronunciadaScorerConfig config;
  memset(&config, 0, sizeof(config));
  config.num_threads = num_threads;
  return PronunciadaCreateScorerFromBuffers(&config, model, model_size, bundle,
                                            bundle_size);
}

void PronunciadaWasmDestroy(const PronunciadaScorer *scorer) {
  PronunciadaDestroyScorer(scorer);
}

const char *PronunciadaWasmLanguage(const PronunciadaScorer *scorer) {
  return PronunciadaScorerLanguage(scorer);
}

// ---- the threaded page's path (the scorer holds no speech model)

void *PronunciadaWasmCreateExternal(const void *bundle, uint32_t bundle_size) {
  pronunciada::PronunciationScorerConfig config;
  config.external_model = true;
  config.num_threads = 1;  // the small models inside this module: one thread
  if (!bundle) return nullptr;
  try {
    auto e = std::make_unique<External>();
    e->scorer = pronunciada::PronunciationScorer::Create(nullptr, 0, bundle, bundle_size, config);
    if (!e->scorer) return nullptr;
    return e.release();
  } catch (...) {
    return nullptr;
  }
}

void PronunciadaWasmDestroyExternal(void *h) { delete static_cast<External *>(h); }

const char *PronunciadaWasmExternalLanguage(void *h) {
  return h ? static_cast<External *>(h)->scorer->Language().c_str() : "";
}

const char *PronunciadaWasmExternalError(void *h) {
  return h ? static_cast<External *>(h)->error.c_str() : "no scorer";
}

// Returns the number of model runs the recording needs, or -1 (see Error).
int32_t PronunciadaWasmPrepare(void *h, const float *samples, int32_t n,
                               int32_t sample_rate, const char *target_json) {
  External *e = static_cast<External *>(h);
  if (!e) return -1;
  e->error.clear();
  e->outputs.clear();
  e->prepared = pronunciada::PronunciationScorer::Prepared();
  e->target = pronunciada::Target();
  if (!target_json || n < 0 || (n > 0 && !samples)) {
    e->error = "no target or no samples were given";
    return -1;
  }
  try {
    if (!pronunciada::ParseTarget(target_json, &e->target, &e->error)) return -1;
    e->prepared = e->scorer->Prepare(samples, n, sample_rate, e->target);
  } catch (const std::exception &ex) {
    e->prepared = pronunciada::PronunciationScorer::Prepared();
    e->error = std::string("scoring failed: ") + ex.what();
    return -1;
  } catch (...) {
    e->prepared = pronunciada::PronunciationScorer::Prepared();
    e->error = "scoring failed";
    return -1;
  }
  if (!e->prepared.error.empty()) {
    e->error = e->prepared.error;
    return -1;
  }
  e->outputs.assign(e->prepared.plan.runs.size(), pronunciada::ModelOutput());
  return static_cast<int32_t>(e->prepared.plan.runs.size());
}

namespace {
// Run k of the prepared recording, or NULL when there is no such run.
bool HasRun(void *h, int32_t k) {
  External *e = static_cast<External *>(h);
  return e && k >= 0 && static_cast<size_t>(k) < e->prepared.plan.runs.size() &&
         static_cast<size_t>(k) < e->outputs.size();
}
}  // namespace

// Run k's input: features [num_fbank][80] (the pointer stays valid until the
// next Prepare).
const float *PronunciadaWasmRunFeatures(void *h, int32_t k) {
  if (!HasRun(h, k)) return nullptr;
  return static_cast<External *>(h)->prepared.plan.runs[k].features.data();
}
int32_t PronunciadaWasmRunFrames(void *h, int32_t k) {
  if (!HasRun(h, k)) return 0;
  return static_cast<External *>(h)->prepared.plan.runs[k].num_fbank;
}

// The internal layers to return besides log_probs, one name per line.
char *PronunciadaWasmOutputNames(void *h) {
  std::string s;
  if (!h) return CopyOut(s);
  for (const std::string &name : static_cast<External *>(h)->prepared.outputs) {
    s += name;
    s += "\n";
  }
  return CopyOut(s);
}

// One output of run k: "log_probs" or a layer name; data is [num_frames][dim]
// (num_frames: the model's log_probs_len). Copied.
void PronunciadaWasmSetOutput(void *h, int32_t k, const char *name,
                              const float *data, int32_t num_frames, int32_t dim) {
  // a run that does not exist, or a size that cannot be: ignored; Finish then reports the
  // missing output as an error
  if (!HasRun(h, k) || !name || !data || num_frames < 0 || dim <= 0) return;
  pronunciada::ModelOutput &o = static_cast<External *>(h)->outputs[k];
  o.num_frames = num_frames;
  std::vector<float> v(data, data + static_cast<size_t>(num_frames) * dim);
  if (std::string(name) == "log_probs") {
    o.vocab = dim;
    o.log_probs = std::move(v);
  } else {
    o.layers[name] = std::move(v);
    o.layer_dim[name] = dim;
  }
}

// adapter: nonzero (the default meaning) runs the language's output
// adapter, as released. 0 scores the speech model's raw posteriors instead;
// a no-op for a language whose bundle has none. Experimental: the
// downstream calibrators were fitted on adapted posteriors, so scores with
// the adapter off are off their calibration.
char *PronunciadaWasmFinish(void *h, float strictness, int32_t adapter) {
  External *e = static_cast<External *>(h);
  if (!e) return CopyOut("{\"error\": \"no scorer\"}");
  try {
    pronunciada::PronunciationResult r =
        e->scorer->Finish(e->prepared, e->outputs, e->target, strictness,
                          adapter != 0);
    e->outputs.clear();
    return CopyOut(r.ToJson());
  } catch (...) {
    e->outputs.clear();
    return CopyOut("{\"error\": \"scoring failed\"}");
  }
}

// Returns the result as a JSON string allocated with malloc(); the caller
// frees it. On failure the object has one member, "error".
char *PronunciadaWasmScore(const PronunciadaScorer *scorer,
                           const float *samples, int32_t n,
                           int32_t sample_rate, const char *target_json,
                           float strictness, int32_t adapter) {
  const PronunciadaResult *r =
      PronunciadaScore(scorer, samples, n, sample_rate, target_json, strictness,
                       adapter);
  std::string json = r ? r->json : "{\"error\": \"no scorer or no target\"}";
  PronunciadaDestroyResult(r);
  return CopyOut(json);
}

}  // extern "C"

int main() { return 0; }
