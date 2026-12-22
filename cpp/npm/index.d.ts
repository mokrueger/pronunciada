export declare const LANGUAGES: readonly string[];
export declare const FILES: string;

export interface ScorerOptions {
  /** One of LANGUAGES. Required unless `bundle` is given as bytes. */
  lang?: string;
  /** URL or bytes of the speech model (52 MB). Default: FILES + "model.onnx". */
  model?: string | Uint8Array | ArrayBuffer;
  /** URL or bytes of the language file (3 to 11 MB). Default: FILES + "pronunciada-<lang>.bin". */
  bundle?: string | Uint8Array | ArrayBuffer;
  /** Threads for the speech model. Default 1; more needs a cross-origin isolated page. */
  threads?: number;
  onProgress?: (p: { url: string; loaded: number; total: number }) => void;
  /** Where pronunciada-module.wasm is, if your bundler moves it. */
  locateFile?: (name: string) => string;
}

export interface PhoneScore {
  ipa: string;
  prob: number;
  start: number;
  end: number;
  /** Korean identity head. Omitted on unjudged or missing sounds. */
  expected_class?: string;
  /** Highest-scoring non-target Korean class, even when the target wins. */
  rival_class?: string;
  /** Natural log of target support divided by rival support. Negative favors the rival. */
  identity_margin?: number;
  /** Winning Korean class. Omitted on a tie. This is a model estimate. */
  predicted_class?: string;
  /** Full Korean identity softmax, keyed by class. Independent of acceptability. */
  class_probs?: Record<string, number>;
  [key: string]: unknown;
}
export interface WordScore { text: string; prob: number; start: number; end: number; phones: PhoneScore[]; [key: string]: unknown }
export interface SentenceScore { prob: number; words: WordScore[]; [key: string]: unknown }

export interface ScoreOptions {
  /**
   * false scores the speech model's raw posteriors instead of running the language's output
   * adapter. Default true (the released behaviour); a no-op for a language whose bundle has no
   * adapter. Experimental: the downstream calibrators were fitted on adapted posteriors, so
   * scores with the adapter off are off their calibration.
   */
  adapter?: boolean;
}

export interface Scorer {
  readonly language: string;
  /** samples: mono, 16 kHz, in [-1, 1]. target: the output of pronunciada.core.phones_for in Python. */
  score(samples: Float32Array, target: object | string, strictness?: number, options?: ScoreOptions): SentenceScore;
  /** strictness left out, options passed in its place. */
  score(samples: Float32Array, target: object | string, options: ScoreOptions): SentenceScore;
  free(): void;
}

export declare function createScorer(options?: ScorerOptions): Promise<Scorer>;
export declare function to16k(audioBuffer: AudioBuffer): Promise<Float32Array>;
