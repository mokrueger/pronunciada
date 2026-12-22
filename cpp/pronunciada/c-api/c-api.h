// pronunciada/c-api/c-api.h
//
// Copyright (c)  2026  Moglearn

#ifndef PRONUNCIADA_C_API_C_API_H_
#define PRONUNCIADA_C_API_C_API_H_

// C API of the pronunciation scorer.
//
//   PronunciadaScorerConfig config;
//   memset(&config, 0, sizeof(config));
//   config.model = "model.q4.onnx";
//   config.bundle = "pronunciada-en.bin";
//   const PronunciadaScorer *scorer = PronunciadaCreateScorer(&config);
//   if (!scorer) { ... the reason is on standard error ... }
//   const PronunciadaResult *r =
//       PronunciadaScore(scorer, samples, n, 16000, target_json, 0.5f, 1);
//   if (r && !r->error[0]) { ... r->prob, r->words[i].prob, r->sounds[j].prob ... }
//   PronunciadaDestroyResult(r);
//   PronunciadaDestroyScorer(scorer);
//
// Every struct returned by the library is owned by the library and freed
// with the matching Destroy function. New fields are only ever added at the
// end of a result struct, and callers never allocate one, so a program built
// against an older header keeps working.
//
// Failures. No function throws a C++ exception or ends the process on bad
// input: a function that cannot do its work returns what its comment says
// (NULL, "" or a result whose `error` is set).
//
// Threads. Use one scorer from one thread at a time: calls on the same
// scorer must not overlap. Separate scorers may be used from separate
// threads, and a result may be read and destroyed on any thread.
//
// Limits. A recording of up to 120 seconds and a target of up to 4,000
// sounds are scored; beyond either, PronunciadaScore returns a result whose
// `error` says so.

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32)
#if defined(PRONUNCIADA_BUILD_SHARED_LIBS)
#define PRONUNCIADA_API __declspec(dllexport)
#else
#define PRONUNCIADA_API
#endif
#else
#define PRONUNCIADA_API __attribute__((visibility("default")))
#endif

/// The one struct the caller allocates. Set every byte to zero first
/// (memset, or `= {0}`), then set the fields you need: zero is the default of
/// every field, and a field added by a later version of the library is then
/// at its default too. Fields are only ever added at the end; none is removed
/// or reordered. The library and the code that fills the struct must be
/// built from the same version of this header: a program built with an older
/// header passes a shorter struct than a newer library reads.
typedef struct PronunciadaScorerConfig {
  /// The speech model, model.q4.onnx. A language that scores tones needs
  /// model.q4.scoring.onnx.
  const char *model;
  /// The language bundle, pronunciada-<lang>.bin.
  const char *bundle;
  /// Threads of the speech model; 0 = ONNX Runtime's default.
  int32_t num_threads;
  /// "cpu" (NULL or "" means "cpu").
  const char *provider;
  /// 1 to print what is loaded.
  int32_t debug;
  /// Lead-in recordings for short clips. 0: the default (French only).
  /// 1: also for the languages whose bundle ships them as an option.
  /// -1: never.
  int32_t lead_in;
} PronunciadaScorerConfig;

typedef struct PronunciadaSound {
  /// The expected sound (IPA).
  const char *ipa;
  /// Probability that the sound was right, at the strictness of the call.
  float prob;
  float prob_lenient;
  float prob_strict;
  /// Seconds.
  float start;
  float end;
  /// Reserved for the per-sound contrast score; -1 = not computed.
  float contrast;
} PronunciadaSound;

typedef struct PronunciadaSyllable {
  const char *text;
  int32_t first_sound;
  int32_t num_sounds;
  float start;
  float end;
  /// Mandarin: the expected and the heard tone, 1-5; 0 = none.
  int32_t tone_expected;
  int32_t tone_heard;
  /// Probability that the tone was right; -1 = not scored.
  float tone_prob;
  /// Mandarin: the per-character score; -1 = none.
  float prob;
  /// The expected stress: 1 primary, 2 secondary, 0 none; -1 = unset.
  int32_t stress_expected;
  /// On the syllable with primary stress of a word with two or more
  /// syllables: probability that the stress is there; -1 = not scored.
  float stress_prob;
} PronunciadaSyllable;

typedef struct PronunciadaWord {
  const char *text;
  /// sounds_prob x present_prob x the tone or stress factor, where the
  /// language has one.
  float prob;
  float sounds_prob;
  /// Probability that the word was said at all.
  float present_prob;
  /// The word's tone factor; -1 = none.
  float tone_prob;
  int32_t omitted;
  float start;
  float end;
  int32_t first_sound;
  int32_t num_sounds;
  int32_t first_syllable;
  int32_t num_syllables;
  /// Probability that the word's stress is right; -1 = none.
  float stress_prob;
} PronunciadaWord;

typedef struct PronunciadaResult {
  /// "" on success; otherwise why the target could not be scored, and the
  /// other fields are unset.
  const char *error;
  /// Sentence probability.
  float prob;
  float strictness;
  /// Share of the words that were said.
  float completeness;
  int32_t num_words;
  int32_t num_syllables;
  int32_t num_sounds;
  const PronunciadaWord *words;
  const PronunciadaSyllable *syllables;
  const PronunciadaSound *sounds;
  /// Newline-separated; "" when there is none.
  const char *warnings;
  /// The same result as a JSON object.
  const char *json;
} PronunciadaResult;

typedef struct PronunciadaScorer PronunciadaScorer;

/// Returns NULL when config is NULL or not valid, a file cannot be loaded,
/// the bundle does not match this version of the library, or the model and
/// the bundle do not belong together (the reason is printed to standard
/// error).
PRONUNCIADA_API const PronunciadaScorer *PronunciadaCreateScorer(
    const PronunciadaScorerConfig *config);

/// The model and the bundle from memory (Android assets, WebAssembly).
/// config->model and config->bundle are ignored. Both buffers are copied or
/// read before the call returns. Returns NULL in the cases of
/// PronunciadaCreateScorer, and when model or bundle is NULL.
PRONUNCIADA_API const PronunciadaScorer *PronunciadaCreateScorerFromBuffers(
    const PronunciadaScorerConfig *config, const void *model,
    uint64_t model_size, const void *bundle, uint64_t bundle_size);

/// Frees a scorer. NULL is allowed. Does not fail.
PRONUNCIADA_API void PronunciadaDestroyScorer(const PronunciadaScorer *scorer);

/// The language of the bundle, for example "en". Owned by the scorer.
/// Returns "" when scorer is NULL.
PRONUNCIADA_API const char *PronunciadaScorerLanguage(
    const PronunciadaScorer *scorer);

/// Scores a recording against its expected sounds.
///
/// @param samples      mono samples in [-1, 1]; values outside are clipped,
///                     and a value that is not a number counts as silence
/// @param n            number of samples, at most 120 seconds of them
/// @param sample_rate  must be 16000
/// @param target_json  the "pronunciada-target" version 1 JSON object
/// @param strictness   0 lenient .. 1 strict; 0.5 is the default operating point
/// @param adapter      1 (the default meaning, pass 1) runs the language's
///                     output adapter, the released behaviour. 0 scores the
///                     speech model's raw posteriors instead; a no-op for a
///                     language whose bundle has none. Experimental: the
///                     downstream calibrators were fitted on adapted
///                     posteriors, so scores with the adapter off are off
///                     their calibration.
/// @return the result; free it with PronunciadaDestroyResult().
///
/// On failure the result's `error` is not "" and says why: no scorer, no
/// target or no samples given, n negative, a sample rate other than 16000, a
/// recording that is too long, a target that is malformed, for another
/// language or too long, or an error while scoring. Its counts are then 0,
/// and `json` is {"error": "..."}. NULL is returned only when there is no
/// memory left for the result itself.
PRONUNCIADA_API const PronunciadaResult *PronunciadaScore(
    const PronunciadaScorer *scorer, const float *samples, int32_t n,
    int32_t sample_rate, const char *target_json, float strictness,
    int32_t adapter);

/// Frees a result. NULL is allowed. Does not fail.
PRONUNCIADA_API void PronunciadaDestroyResult(const PronunciadaResult *result);

#ifdef __cplusplus
}  // extern "C"
#endif

#endif  // PRONUNCIADA_C_API_C_API_H_
