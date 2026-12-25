# Chinese spell checker implementation report

## Delivered implementation

The patch adds a separate, opt-in `ChineseSpellChecker` C++ API to the Hunspell library and integrates it into the existing `hunspell` executable. Existing `Hunspell::spell()` and `Hunspell::suggest()` implementations are not modified. Select `-d zh_CN` or `-d zh_TW` to activate the Chinese text-level path; the same executable continues to use the original Hunspell engine for ordinary `.aff` / `.dic` dictionaries.

Implemented capabilities:

- Strict UTF-8 validation with original-input half-open byte offsets; no whole-input UTF-32 conversion.
- Byte-oriented trie over a frequency lexicon, word DAG, unknown-character fallback, unigram scoring, and bounded top-path segmentation.
- Bigram-aware segmentation with previous-word-ID DP state, a 32-state beam per position, and up to 8 final paths.
- Trie-guided Levenshtein candidate search over Unicode code points; insertions, deletions, and substitutions are supported. Adjacent transposition is not a special operation.
- Optional weighted homophone/visual confusion substitutions from a user-supplied TSV resource.
- Smoothed/interpolated bigram scoring with left and right context for replacement ranking.
- Candidate ranking against the best unchanged segmentation of the same byte span, conservative thresholds, overlap resolution, and no automatic rewriting.
- Offline tokenized-corpus unigram/bigram builder, confusion-table validator, labeled evaluation utility, benchmark utility, and synthetic self-test.

## Build and test results

The integrated checkout (Hunspell 1.7.6) was regenerated with `autoreconf -fi`, configured with `./configure --disable-nls` (gettext tools are not installed in this environment), built with `make`, and tested with `make check`:

- Complete library, `hunspell` executable, helper tools, and tests linked successfully.
- `make check` passed all 195 upstream tests.
- `make -C src/tools check` ran `chinese_spellchecker_test`, `chinese_spellchecker_cli_test`, and the `hunspell -d zh_CN` stdin/file smoke recipes successfully.
- Unsupported Chinese-mode options (`-F`, `-G`, `-r`, `--trace`, parser formats, `-a`, stemming/analysis, personal dictionaries, and multi-dictionary dispatch) fail with explicit diagnostics.

Earlier focused compilation with GCC 14.2.0 using C++11 and `-Wall -Wextra -Wpedantic -Werror` also passed:

- `chinese_spellchecker_test` — PASS.
- `chinese_spellcheck_cli` helper — compiled in the focused C++ integration test.
- `chinese_model_builder` — compiled and exercised; generated deterministic unigram/bigram TSV from a tokenized two-line fixture.
- `chinese_spellchecker_eval` — compiled and exercised.
- `chinese_spellchecker_benchmark` — compiled and exercised.
- AddressSanitizer + UndefinedBehaviorSanitizer self-test with leak detection — PASS.
- `chinese_confusion_validator` — compiled and exercised against the synthetic confusion table.
- Model-builder sentence-boundary smoke test — passed; adjacent tokens on separate input lines were not joined into a bigram.

### Synthetic evaluation result

Command:

```sh
./chinese_spellchecker_eval \
  src/tools/testdata/chinese-synthetic.lexicon \
  src/tools/testdata/chinese-synthetic-eval.tsv \
  src/tools/testdata/chinese-synthetic.confusions \
  src/tools/testdata/chinese-synthetic.bigrams
```

Results on exactly the same six samples (2 clean, 4 typo spans):

| Metric | Unigram + bigram | Unigram only |
|---|---:|---:|
| TP / FP / FN | 4 / 0 / 0 | 4 / 2 / 0 |
| Precision | 1.00 | 0.67 |
| Recall | 1.00 | 1.00 |
| Clean-sample false-positive rate | 0.00 | 0.50 |
| Top-1 accuracy on detected spans | 1.00 | 0.75 |
| Top-3 accuracy on detected spans | 1.00 | 1.00 |

The two synthetic clean examples include contextually valid `北京` and `上海` even though the fixture gives the confusable alternatives `北景` and `上嗨` larger unigram counts. This is a deliberate smoke test for bigram context, not a realistic corpus. The 100% synthetic scores do not establish real-world Chinese accuracy or coverage.

### Synthetic throughput smoke benchmark

Environment: Linux x86_64, AMD EPYC 9V74, GCC 14.2.0, `-O2`. Input: 10,000 repetitions of one 18-byte synthetic typo line (180,000 bytes total); lexicon contains only a small synthetic fixture.

- Lexicon load: 0.130 ms
- Confusion load: 0.019 ms
- Bigram load: 0.009 ms
- Check total: 368.54 ms
- Average: 0.0369 ms/line
- Throughput: 0.466 MiB/s
- Maximum resident set size reported by `/usr/bin/time -v`: 1,796 KiB

This is only a smoke benchmark with a tiny lexicon and repeated short input. It must not be used to predict performance with a production dictionary or large model.

## Data and accuracy status

No production lexicon, pinyin table, visual-confusion dataset, or licensed Chinese corpus was supplied or bundled. The confusion fixture is synthetic. The corpus builder requires pre-tokenized sentences and does not perform Chinese segmentation. The evaluation harness is available for a separately held-out labeled corpus, but no representative real corpus was available here. Real-world precision, recall, top-K accuracy, and 99% coverage remain unknown.

## Follow-up CLI integration

The main `hunspell` executable now recognizes `-d zh_CN` and `-d zh_TW`. It locates `<name>.lexicon` plus optional `<name>.confusions` and `<name>.bigrams` through the normal dictionary search path (`DICPATH` included), with per-file `HUNSPELL_CHINESE_*` overrides. The default Chinese output is a line/byte-span diagnostic report; `-l` emits suspicious spans, while `-w` (one-word-per-line input) and `-L` emit affected lines. Chinese mode is UTF-8 plain-text only; Ispell pipe mode, parser/formats, stemming/analysis, automatic rewrite, personal dictionaries (`-p`, `WORDLIST`, and an existing default `~/.hunspell_<name>` file), and options whose semantics are not implemented are explicitly rejected rather than silently ignored. The former standalone `chinese_spellcheck` executable is not built; the single user-facing executable is `hunspell`. A focused CLI helper test covers stdin/file streams, CRLF, line-oriented output and the 16 MiB pre-allocation line limit; `make check` smoke recipes cover stdin/file dispatch. The complete executable was linked and exercised in this checkout.

## Integration and verification results

- Verified on a complete Hunspell 1.7.6 checkout: `autoreconf -fi`, `./configure --disable-nls`, `make`, and `make check` all succeeded; all 195 upstream tests passed together with the Chinese self-tests and CLI smoke recipes.
- The integration updates `src/hunspell/Makefile.am`, `src/tools/Makefile.am`, `src/tools/hunspell.cxx`, and the CMake header install list.
- The libtool interface version was bumped from `2:2:2` to `3:0:3` in accordance with the Makefile comment (additive public API, no SONAME change); the CMake library version was updated to `0.3.3` to match.
- The standalone `chinese_spellcheck` executable is not built; the unified `hunspell` CLI performs the language dispatch.

## Known functional limitations

- The checker analyzes contiguous Han-script runs; other scripts and punctuation are preserved and delimit context.
- Candidate replacement words are at least two code points. Single-character typo detection is not attempted to avoid a large false-positive surface.
- Candidate windows are limited to 1–3 tokens by default; segmentation is bounded to 32 states per position and 8 retained paths.
- Edit distance is limited to 1 by default and at most 2. Adjacent transposition is not separately modeled.
- Confusion substitutions are only as good as the supplied resource; the runtime does not infer pinyin or image similarity.
- Bigram counts must reference words in the loaded lexicon. The model builder consumes tokenized text and does not train a segmenter.
- The checker is a separate C++ text-level engine dispatched by the main `hunspell` CLI for `zh_CN` and `zh_TW`. The legacy C API and `Hunspell::spell()` / `suggest()` word-level semantics remain unchanged.

## Recommended next validation

1. Prepare a licensed production lexicon and held-out labeled corpus; run the evaluation utility with unigram-only and bigram-enabled models.
2. Benchmark with the actual lexicon, confusion resource, and bigram model before setting deployment defaults.
