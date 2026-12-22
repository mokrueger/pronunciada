// node test/adapter.mjs
//
// Checks the `adapter` score() option (README.md, "Adapter option"):
//   - on (the default) must equal explicit `{ adapter: true }`, and leaving the option out.
//   - on and off must differ on a foreign-accented Korean clip, since the adapter is what hides
//     the accent evidence for this language.
// A fresh scorer is used for the "on" and the "off" calls so that no per-waveform cache (there is
// none at the npm layer, but this is the behaviour under test) can serve one call's posteriors to
// the other.
//
// Needs network access once (the model and the Korean language file are downloaded the way the
// package normally does, then kept in this process only) and a local Korean test clip; both are
// optional — the check is skipped, not failed, when either is unavailable, since the clip is a
// personal recording that does not ship with this package.
import { readFileSync, existsSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { createScorer } from '../index.mjs';

const here = fileURLToPath(new URL('.', import.meta.url));
const TARGET = readFileSync(`${here}fixtures/ko-오늘은-target.json`, 'utf8');
const CLIP = process.env.PRONUNCIADA_KO_CLIP ||
  '/Users/moritz/Desktop/pronunciada-ko-test/10_german_Anna_Onürün.wav';

function wav16k(buf) {
  const v = new DataView(buf.buffer, buf.byteOffset, buf.byteLength);
  let at = 12, fmt = 1, bits = 16, rate = 0, ch = 1;
  for (; at + 8 <= buf.length;) {
    const id = String.fromCharCode(...buf.subarray(at, at + 4)), n = v.getUint32(at + 4, true);
    if (id === 'fmt ') { fmt = v.getUint16(at + 8, true); ch = v.getUint16(at + 10, true); rate = v.getUint32(at + 12, true); bits = v.getUint16(at + 22, true); }
    if (id === 'data') {
      if (rate !== 16000 || ch !== 1) throw new Error('test clip must be 16 kHz mono');
      const out = new Float32Array(n / (bits / 8));
      for (let i = 0; i < out.length; i++) out[i] = fmt === 3 ? v.getFloat32(at + 8 + 4 * i, true) : v.getInt16(at + 8 + 2 * i, true) / 32768;
      return out;
    }
    at += 8 + n + (n & 1);
  }
  throw new Error('no data chunk');
}

function assert(cond, message) {
  if (!cond) throw new Error(`assertion failed: ${message}`);
}

async function main() {
  if (!existsSync(CLIP)) {
    console.log(`skip: no Korean test clip at ${CLIP} (set PRONUNCIADA_KO_CLIP to run this check)`);
    return;
  }

  let samples;
  try {
    samples = wav16k(readFileSync(CLIP));
  } catch (e) {
    console.log(`skip: could not read ${CLIP}: ${e.message}`);
    return;
  }

  let onScorer, onDefaultScorer, offScorer;
  try {
    [onScorer, onDefaultScorer, offScorer] = await Promise.all([
      createScorer({ lang: 'ko' }),
      createScorer({ lang: 'ko' }),
      createScorer({ lang: 'ko' }),
    ]);
  } catch (e) {
    console.log(`skip: could not fetch the model or the Korean language file: ${e.message}`);
    return;
  }

  try {
    const onResult = onScorer.score(samples, TARGET, 0.5, { adapter: true });
    const defaultResult = onDefaultScorer.score(samples, TARGET);
    const offResult = offScorer.score(samples, TARGET, 0.5, { adapter: false });

    assert(typeof onResult.prob === 'number' && typeof offResult.prob === 'number',
      'score() must return a numeric sentence prob');

    for (const result of [onResult, offResult]) {
      const phones = result.words.flatMap(w => w.phones);
      assert(phones.some(p => p.expected_class === 'ɯ'), 'Korean ㅡ must use its identity class');
      for (const p of phones) {
        if (p.expected_class == null) continue;
        assert(p.end > p.start && p.rival_class && p.rival_class !== p.expected_class,
          'the rival must be a different class on a nonempty sound');
        assert(Number.isFinite(p.identity_margin), 'identity margin must be finite');
        const entries = Object.entries(p.class_probs);
        assert(entries.length > 2 && entries.every(([, v]) => Number.isFinite(v) && v >= 0 && v <= 1),
          'class probabilities must be in range');
        assert(Math.abs(entries.reduce((sum, [, v]) => sum + v, 0) - 1) < 1e-5,
          'class probabilities must sum to one');
        const other = Math.max(...entries.filter(([c]) => c !== p.expected_class).map(([, v]) => v));
        assert(p.class_probs[p.rival_class] === other, 'strongest rival must match distribution');
        const winner = p.identity_margin === 0 ? undefined :
          (p.identity_margin > 0 ? p.expected_class : p.rival_class);
        assert(p.predicted_class === winner, 'identity winner must agree with the margin');
      }
    }
    const silent = onScorer.score(new Float32Array(16000), TARGET);
    assert(silent.words.every(w => w.phones.every(p => p.rival_class == null && p.class_probs == null)),
      'silence must not produce alternatives');

    // on == default: leaving the option out must be bit-identical to passing adapter: true.
    assert(onResult.prob === defaultResult.prob,
      `adapter:true (${onResult.prob}) must equal the default (${defaultResult.prob})`);
    assert(JSON.stringify(onResult.words) === JSON.stringify(defaultResult.words),
      'adapter:true and the default must give identical word scores');

    // on vs off must differ on this foreign-accented clip: the adapter is what hides the accent
    // evidence, so switching it off must move the sentence probability by more than noise.
    const delta = Math.abs(onResult.prob - offResult.prob);
    assert(delta > 0.05,
      `adapter on (${onResult.prob}) and off (${offResult.prob}) must differ by more than 0.05 ` +
      `on an accented clip; got ${delta}`);

    console.log(`ok: adapter on ${onResult.prob.toFixed(4)} == default ${defaultResult.prob.toFixed(4)}, ` +
      `off ${offResult.prob.toFixed(4)} (|on - off| = ${delta.toFixed(4)})`);
  } finally {
    onScorer.free();
    onDefaultScorer.free();
    offScorer.free();
  }
}

await main();
