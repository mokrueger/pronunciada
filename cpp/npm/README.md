# pronunciada

Pronunciation scoring that runs in the browser and in Node. Give it a recording and the sounds the
speaker was meant to say; it returns a score for the sentence, each word and each sound, with times.
Ten languages, one 52 MB model, no server. The audio never leaves the device.

This is the WebAssembly build of [Pronunciada](https://github.com/moglearn/pronunciada). On the ten
sample recordings of the project (one per language) it returns the same scores as the Python
package, to four decimals. Try it: [demo.pronunciada.dev](https://demo.pronunciada.dev).

```bash
npm install @mokrueger/pronunciada
```

```js
import { createScorer, to16k } from '@mokrueger/pronunciada';

const scorer = await createScorer({ lang: 'en' });        // downloads the model and the language file once

const audio = await new AudioContext().decodeAudioData(await recording.arrayBuffer());
const result = scorer.score(await to16k(audio), target);

result.prob;                                              // 0 to 1: the sentence
for (const w of result.words) console.log(w.text, w.prob, w.start, w.end);
```

## Where `target` comes from

The package scores; it does not turn text into sounds. That step needs dictionaries that are too
large for a web page, so it is done ahead of time with the Python package, once per sentence:

```bash
pip install pronunciada
python -c "import json; from pronunciada.core import phones_for; print(json.dumps(phones_for('Good morning', 'en')))" > good-morning.json
```

Ship the JSON with your app and pass it to `score()`. Make it with `pronunciada` 1.3.2 or later:
earlier versions left out two marks per word (`uncertain`, `oov`) that the scorer reads, and the
scores of numbers and abbreviations differ without them. For sentences typed by the user, run
[`scripts/text_targets_server.py`](https://github.com/moglearn/pronunciada/blob/main/scripts/text_targets_server.py)
on your own server; only the text is sent to it.

## Files it downloads

| File | Size | Loaded |
|---|---|---|
| `pronunciada-module.wasm` (in this package) | 13 MB | with the package |
| `model.onnx` | 52 MB | once, for all languages |
| `pronunciada-<lang>.bin` | 3 to 11 MB | once per language |

The model and the language files come from the project's Hugging Face Space and are kept in
the browser's Cache Storage. To host them yourself, pass `model` and `bundle` as URLs or as bytes:

```js
const scorer = await createScorer({ lang: 'ja', model: '/models/model.onnx', bundle: '/models/pronunciada-ja.bin' });
```

If your bundler moves the `.wasm` file, say where it is: `createScorer({ ..., locateFile: (name) => '/assets/' + name })`.

## API

- `createScorer({ lang, model?, bundle?, threads?, onProgress?, locateFile? })` resolves to a scorer.
  Languages: `de en es fr it ja ko pt ru zh`.
- `scorer.score(samples, target, strictness = 0.5, options = {})`: `samples` is a mono `Float32Array`
  at 16 kHz in [-1, 1]. `options.adapter` is described below. Returns `{ prob, scores, completeness,
  warnings, words: [{ text, prob, start, end, omitted, phones: [{ ipa, prob, start, end }] }] }`.
  Throws an `Error` for a target it cannot read.
- `scorer.free()` releases its memory.
- `to16k(audioBuffer)`: a browser `AudioBuffer` as mono 16 kHz samples.

## Speed and memory

An 11 second recording is scored in about 0.75 s in Node on a laptop with one thread. One language
needs about 300 MB of memory while a recording is scored. Use one scorer from one place at a time.

## Adapter option (experimental)

Most languages' bundle carries a small adapter that corrects the speech model's raw output before
it is scored, trained on native speech. `score(samples, target, strictness, { adapter: false })`
skips it and scores the raw posteriors instead. It is a no-op for a language whose bundle has none.

This is experimental and off the package's calibration: the downstream calibrators (the models that
turn evidence into the reported probabilities) were fitted on adapted posteriors, so scores with
the adapter off are not on the same scale as the default. Default is `adapter: true`, unchanged from
the released behaviour.

```js
const onAdapter = scorer.score(samples, target);                          // default: adapter on
const offAdapter = scorer.score(samples, target, 0.5, { adapter: false });
```

## Not in this build

The Python package's word timings for playback (`timings`), its model for one-word prompts and its
experimental live scoring are not in the WebAssembly build yet. A one-word prompt is scored with the
sentence model.

## License

Apache-2.0. The model and data licences are listed in the project's
[NOTICE](https://github.com/moglearn/pronunciada/blob/main/NOTICE).

## Korean sound alternatives

For an aligned, judged Korean sound, the identity head reports its preferred
Korean class in both adapter modes. Use the per-phone fields from the same
score call. No extra inference is needed.

```js
for (const word of result.words) {
  for (const phone of word.phones) {
    if (phone.predicted_class == null) continue;
    console.log(phone.expected_class, phone.predicted_class,
                phone.rival_class, phone.identity_margin);
  }
}
```

- `expected_class` is the Korean target category. For example, `tʃ`, `tʃ*`
  and `tʃʰ` represent ㅈ, ㅉ and ㅊ. This label can differ from the IPA token.
- `rival_class` is the strongest **other** class, even if the target wins.
- `identity_margin` is log target support minus log rival support. Positive
  favors the target, negative favors the rival. Near zero the choice is weak.
- `predicted_class` is the winner. Exact ties leave this field absent.

These optional fields are absent on omitted words, empty spans, unsupported
sounds and languages without this Korean head. A low `prob` indicates low
acceptability. It cannot tell you the probability of a particular substitution.
The class prediction is limited to the Korean inventory and can be wrong.

Each judged Korean phone also exposes the complete identity distribution in
`class_probs`, a map from class to softmax probability (0–1, summing to
approximately 1). These scores compare the supported Korean categories and
are separate from the phone's acceptability probability. For a ranked list:

```js
const ranked = Object.entries(phone.class_probs ?? {}).sort((a, b) => b[1] - a[1]);
```
