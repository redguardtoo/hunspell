# Optional Chinese text spell checker

## Scope and compatibility

This is an additive, opt-in UTF-8 text-level component for Hunspell 1.7.x. It does not change the meaning or behavior of the existing word-level `Hunspell::spell()` and `Hunspell::suggest()` APIs. It is independent of `.aff` morphology and `.dic` entries: a Hunspell dictionary is not a frequency corpus and does not provide the token frequencies needed by this checker.

The implementation is deliberately traditional and offline. It does not use HMM, Viterbi, neural networks, LLMs, grammar checking, translation, or runtime network access. It returns candidate suggestions and byte spans; it never rewrites text.

## Architecture

1. Validate the complete input as strict UTF-8 and retain byte boundaries for each code point. The input is not converted wholesale to UTF-32. A bounded code-point sequence is used only for edit-distance/confusion operations.
2. Split text into contiguous Han-script runs. Whitespace, punctuation, Latin text, digits, symbols, and other scripts are preserved as separators and reset the context.
3. Load a separate frequency lexicon into a byte-oriented trie. The trie stores stable word IDs and terminal markers. The lexicon is sorted by UTF-8 word before IDs are assigned, so IDs are deterministic for identical data.
4. Build a word DAG at each Han-code-point boundary. Dictionary matches become edges; an unknown single-code-point fallback edge guarantees a complete path. The segmenter scores paths with unigram log probabilities. When a bigram model is loaded, its DP state includes the previous word ID and uses a deterministic beam of 32 states per input position. Up to 8 final paths are retained for correction analysis. This is a bounded beam approximation, not an unbounded exact search.
5. Inspect bounded spans of 1–3 adjacent tokens across the retained paths. Candidate generation uses trie-guided Levenshtein DP over Unicode code points (insertions, deletions, substitutions; adjacent transposition is not a special operation). Edit distance defaults to 1 and is capped at 2. Candidate and window counts are bounded.
6. Optional confusion data adds weighted one- or two-character substitutions. The `H` and `V` labels identify homophone and visual-confusion provenance; the runtime treats both as candidate-generation hints and relies on lexicon validation plus scoring. No pinyin or visual-similarity database is bundled.
7. Rank each replacement against the unchanged hypothesis over the same original byte span. Scores combine unigram log probability, smoothed/interpolated adjacent-word bigram log probability when available, edit penalty, and confusion cost. `suggestion.score` is the score gain over the best unchanged segmentation of the same span; `edit_distance` is the Unicode-code-point Levenshtein distance, or `-1` for a confusion-table-only candidate. The bigram model uses

   `P(w2|w1) = lambda * (count(w1,w2)+alpha)/(count(w1,*)+alpha*V) + (1-lambda)*P_unigram(w2)`

   and all scoring is in log space. For each non-initial token transition, the implementation uses `(1-w)*log(P_unigram) + w*log(P_bigram-interpolated)`; the first token uses its unigram probability. This avoids adding unigram evidence a second time on top of a bigram probability that already backs off to unigram. Defaults are `alpha=0.1`, `lambda=0.75`, and `w=1.0` (clamped to `[0,1]`). With no bigram model, scoring and segmentation fall back to unigram-only behavior. Punctuation and non-Han text delimit context. Candidate scores are compared with the best unchanged segmentation of the same byte span and its context, so alternate tokenizations do not independently create a false positive.

## Public API

Include `chinese_spellchecker.hxx` and instantiate `ChineseSpellChecker`. Load the lexicon first, then optionally load confusion and bigram resources. `check()` accepts UTF-8 text and returns issues with half-open byte offsets `[begin,end)` into the original input. `false` indicates a missing lexicon, invalid UTF-8, or a configured input/run limit violation; the optional error string explains the failure.

The object is safe for concurrent read-only `check()` calls after all resources are loaded, provided the caller does not call a resource-loading method concurrently. Loading mutates internal state and is not thread-safe. The object owns all loaded data. The feature is opt-in: existing applications continue using Hunspell's word-level API unless they explicitly instantiate this class.

Minimal C++ usage:

```cpp
#include "chinese_spellchecker.hxx"
#include <string>
#include <vector>

ChineseSpellChecker checker;
std::string error;
if (!checker.load_lexicon("zh-lexicon.tsv", &error)) {
  // Handle error.
}
// Optional resources; omit a load call when that model is unavailable.
if (!checker.load_confusions("zh-confusions.tsv", &error)) {
  // Handle error.
}
if (!checker.load_bigrams("zh-bigrams.tsv", &error)) {
  // Handle error.
}
std::vector<ChineseSpellCheckerIssue> issues;
if (!checker.check("我喜欢吃苹菓", issues, &error)) {
  // Handle invalid UTF-8, missing lexicon, or input limits.
}
```

The example deliberately does not call the legacy `Hunspell::spell()` or `suggest()` methods: this is a separate text-level API with explicit UTF-8 frequency resources.

## Data formats

All files are UTF-8 TSV. Blank lines and lines beginning with `#` are ignored. Tabs delimit fields; words may not contain tabs or newlines.

### Lexicon

`word<TAB>positive-frequency`

Example (synthetic only):

```text
# HUNSPELL-CN-UNIGRAM 1
苹果    900
香蕉    800
```

Duplicate words are merged by saturating addition. Malformed UTF-8, non-positive counts, or malformed records fail the load with a line number. No production lexicon is bundled because redistribution rights and coverage must be established independently.

### Confusion table

`source-character<TAB>candidate-character<TAB>H|V[<TAB>nonnegative-cost]`

Each of the first two fields must contain exactly one Han Unicode code point. `H` means homophone candidate; `V` means visually confusable candidate. Costs are optional and default to zero. Data maintainers should put provenance in comment metadata, for example:

```text
# source=...
# version=...
# license=...
# tone_policy=...; polyphonic_characters=...
# script_coverage=simplified|traditional|both
```

The checker validates syntax but cannot verify external licensing or the linguistic correctness of supplied mappings. Confusion data should be conservative; polyphonic characters and tone policy must be reviewed by the data provider.

### Bigram model

`previous-word<TAB>next-word<TAB>positive-count`

Both words must exist in the already-loaded lexicon. Counts are adjacent tokens within a sentence; sentence boundaries must not be crossed. The in-memory implementation uses a hash map keyed by the packed pair of 32-bit word IDs and a per-left-word total. This is simple and fast for a compact model, but has hash-table overhead; measure real model memory before choosing it for a large corpus.

`chinese_model_builder` produces unigram and bigram TSV files from a pre-tokenized corpus, one sentence per line with ASCII-whitespace-separated tokens. It does not segment raw text. Training and evaluation corpora must be separate. Record the corpus source, version, license, tokenization method, and preprocessing outside the generated count files; do not invent counts. `chinese_confusion_validator` validates the confusion TSV syntax and UTF-8 encoding; it cannot certify the linguistic correctness or licensing of the mappings.

## CLI

The main `hunspell` executable dispatches `-d zh_CN` (Simplified Chinese) and `-d zh_TW` (Traditional Chinese) to the text-level checker. It reads plain UTF-8 text from standard input or files, for example:

```sh
printf '我喜欢吃苹菓\n' | hunspell -d zh_CN
hunspell -d zh_TW document.txt
hunspell -d zh_CN -l document.txt
```

The default output is a diagnostic report with line number, half-open UTF-8 byte span, original text, and ranked suggestions; `-l` prints only suspicious spans, while `-w` and `-L` print affected lines (`-w` is intended for one-word-per-line input). No input is rewritten.

For `-d zh_CN`, the checker searches the normal Hunspell dictionary search path (including `DICPATH`) for `zh_CN.lexicon`, and optionally `zh_CN.confusions` and `zh_CN.bigrams`. `zh_TW` uses the corresponding `zh_TW.*` names. `HUNSPELL_CHINESE_LEXICON`, `HUNSPELL_CHINESE_CONFUSIONS`, and `HUNSPELL_CHINESE_BIGRAMS` override individual paths; setting an optional resource variable to `-` disables that resource. The lexicon is required; missing optional confusion/bigram files simply disable those features. All model files are UTF-8 TSV.

Chinese mode currently accepts plain text only and requires UTF-8 input (`-i UTF-8` can be used to declare it explicitly). Hunspell's HTML/XML/ODF/TeX/nroff parsers, Ispell `-a` protocol, analysis/stemming/suffix modes, automatic-rewrite modes, `-G`, rare-word warnings (`-r`), URL/apostrophe options, encrypted dictionaries, and personal dictionaries (`-p`, `WORDLIST`, and an existing default `~/.hunspell_<name>` file) are not yet supported in Chinese mode; they fail with an explicit diagnostic. These options continue to work unchanged for existing word-level dictionaries. `chinese_confusion_validator CONFUSIONS.tsv` checks confusion-table syntax. `chinese_spellchecker_eval` evaluates the labeled TSV format below, and `chinese_spellchecker_benchmark` measures load/check latency on a supplied corpus.

## Limits and limitations

Defaults: 1 MiB input, 4096 Han code points per contiguous run, 24 code points per lexicon word/token/span, 500,000 lexicon entries, 2,000,000 bigram pairs, 100,000 confusion mappings, 3 adjacent segmentation tokens per candidate span, 128 candidate windows per Han run, 8 suggestions per issue, edit distance 1 (maximum configurable value 2), and at most 2 confusion substitutions. Hard caps are 16 MiB input, 16384 code points per Han run, 64 code points per word/token, 1,000,000 lexicon entries, 4,000,000 bigram pairs, and 200,000 confusion mappings. The segmenter retains a 32-state beam per position and up to 8 final paths. Fuzzy trie traversal is capped at 20,000 visited nodes per candidate window; confusion expansion is capped at 2048 recursive visits. Candidate replacement words must contain at least two code points. A candidate that only drops a complete, high-probability token from the span is suppressed; the default probability threshold is 0.02, while low-frequency extra-token candidates can still be considered. The default whole-token-drop threshold and the minimum score gain (1.5 log-score units) are heuristics and should be tuned against held-out data. Input, run, token, model-entry, span, candidate-window, candidate-count, edit-distance, and confusion-expansion limits are bounded by the implementation.

This is a statistical spelling aid, not semantic proofreading. It cannot reliably detect a grammatical or semantic error when the result is also a common valid word. Precision depends heavily on lexicon frequencies, confusion-table quality, and corpus representativeness. A small or biased corpus can cause false positives. No accuracy percentage should be claimed without an independently labeled representative test set.

## Build and test

The new implementation is added to the Hunspell library source list; the main `hunspell` executable includes the Chinese text-level dispatch helper, while the corpus builder, validator, and self-tests are added to the tools build. In a development checkout, regenerate Autotools files after changing `Makefile.am` (for example, run the project's normal `autoreconf`/bootstrap workflow). The self-test uses a small synthetic fixture and is not a real-world accuracy evaluation.

## Labeled evaluation format

`chinese_spellchecker_eval LEXICON.tsv LABELED.tsv [CONFUSIONS.tsv|-] [BIGRAMS.tsv|-]` evaluates a tab-separated dataset with exactly four fields per non-comment row:

- Clean row: `text<TAB>-<TAB>-<TAB>-`
- One expected error: `text<TAB>begin-byte<TAB>end-byte<TAB>acceptable1|acceptable2`

Offsets are half-open UTF-8 byte offsets in the text field. Each typo row represents exactly one expected issue; use separate one-error sentence samples rather than repeating a sentence with multiple expected spans. The evaluator reports issue precision/recall, clean-sample false-positive rate, and top-1/top-3 correction accuracy among exactly detected spans. Keep the evaluation corpus held out from frequency and confusion-resource construction.

The repository includes `src/tools/testdata/chinese-synthetic-*` solely as a deterministic smoke fixture; it is not representative Chinese evaluation data.
