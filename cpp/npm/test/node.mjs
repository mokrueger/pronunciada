// node test/node.mjs <folder with model.onnx, pronunciada-<lang>.bin and samples/<lang>.wav + .target.json> [langs...]
import { readFileSync } from 'node:fs';
import { createScorer, LANGUAGES } from '../index.mjs';

function wav16k(buf) {
  const v = new DataView(buf.buffer, buf.byteOffset, buf.byteLength);
  let at = 12, fmt = 1, bits = 16, rate = 0, ch = 1;
  for (; at + 8 <= buf.length;) {
    const id = String.fromCharCode(...buf.subarray(at, at + 4)), n = v.getUint32(at + 4, true);
    if (id === 'fmt ') { fmt = v.getUint16(at + 8, true); ch = v.getUint16(at + 10, true); rate = v.getUint32(at + 12, true); bits = v.getUint16(at + 22, true); }
    if (id === 'data') {
      if (rate !== 16000 || ch !== 1) throw new Error('test clips are 16 kHz mono');
      const out = new Float32Array(n / (bits / 8));
      for (let i = 0; i < out.length; i++) out[i] = fmt === 3 ? v.getFloat32(at + 8 + 4 * i, true) : v.getInt16(at + 8 + 2 * i, true) / 32768;
      return out;
    }
    at += 8 + n + (n & 1);
  }
  throw new Error('no data chunk');
}

const dir = process.argv[2];
if (!dir) {
  console.log('skip: no fixture folder given (node test/node.mjs <folder> [langs...])');
  process.exit(0);
}
const langs = process.argv.length > 3 ? process.argv.slice(3) : LANGUAGES;
const model = new Uint8Array(readFileSync(`${dir}/model.onnx`));
const out = {};
for (const lang of langs) {
  const scorer = await createScorer({ lang, model, bundle: new Uint8Array(readFileSync(`${dir}/models/pronunciada-${lang}.bin`)) });
  const samples = wav16k(readFileSync(`${dir}/samples/${lang}.wav`));
  const t0 = performance.now();
  const r = scorer.score(samples, readFileSync(`${dir}/samples/${lang}.target.json`, 'utf8'));
  out[lang] = { prob: r.prob, words: r.words.map((w) => w.prob), ms: Math.round(performance.now() - t0), seconds: samples.length / 16000 };
  scorer.free();
}
console.log(JSON.stringify(out));
