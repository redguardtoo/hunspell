# Chinese spell checker implementation progress

## Source inspection

- Applied against a complete Hunspell **1.7.6** checkout (`src/hunspell/hunversion.h`).
- Existing `Hunspell::spell()` and `Hunspell::suggest()` are word-level APIs; they are left unchanged.
- Existing `SuggestMgr::ngsuggest()` is a character/word-form similarity heuristic over Hunspell dictionary roots. It is not an adjacent-token word-bigram language model. The new component therefore keeps a separate text-level model and API.
- Encoding is dictionary-specific in the existing implementation. The new component explicitly requires UTF-8 and does not alter existing `.aff` `SET` behavior.
- The complete checkout includes the root Autotools files, CLI, tools, and upstream test suite. `autoreconf -fi` regenerated the build files; `./configure --disable-nls` was used because gettext tools (`msgfmt`) are not installed in this environment.

## Implemented

- Stage 1: strict UTF-8 validation and byte spans; byte trie; Han-run DAG; unknown fallback; unigram scoring; bounded segmentation paths.
- Stage 2: trie-guided Unicode-code-point Levenshtein search (insert/delete/substitute), bounded candidate spans, conservative score threshold, deterministic candidate ranking.
- Stage 3: optional weighted H/V single-codepoint confusion table and bounded one-/two-character substitution expansion; no linguistic data is bundled.
- Stage 4: optional word-bigram counts, smoothed unigram interpolation, previous-word-ID DP beam, left/right context replacement scoring, and a tokenized-corpus model builder.
- Additive public C++ API, command-line checker, synthetic self-test, and design documentation.

## Validation performed

- `g++ -std=c++11 -Wall -Wextra -Wpedantic ...` — passed.
- `./chinese_spellchecker_test` — passed, including mixed UTF-8/ASCII input, exact byte offsets, malformed UTF-8, empty input, `苹菓 -> 苹果`, unigram ranking, bigram ranking change, and two-character confusion substitutions.
- AddressSanitizer + UndefinedBehaviorSanitizer build and self-test — passed with leak detection enabled.
- Model-builder compilation — passed.

## Not verified / remaining work

- The production lexicon, pronunciation/visual confusion data, and licensed training/evaluation corpora are not supplied. Real-world precision/recall and coverage are unknown.
- A small synthetic throughput/RSS smoke benchmark was run, but performance and peak memory on a representative production Chinese corpus have not been measured.

## Final validation additions

- Added a labeled evaluation utility and a tiny synthetic dataset. Result: 6 samples (2 clean, 4 typo spans), TP=4, FP=0, FN=0, precision=1.0, recall=1.0, clean-sample FPR=0.0, top-1/top-3=1.0. This is a synthetic smoke result only.
- Added a benchmark utility. On 10,000 repeated 18-byte synthetic typo lines with the tiny fixture model, optimized GCC 14.2.0 build measured 368.54 ms total checking time, 0.0369 ms/line, 0.466 MiB/s, and 1,796 KiB maximum RSS. Not representative of production data.
- Final `-Werror` C++11 builds and ASan/UBSan self-test passed.
- Full checkout verification: `make` succeeded and `make check` passed all 195 upstream tests. The tools `make check` target also ran `chinese_spellchecker_test`, `chinese_spellchecker_cli_test`, and the `hunspell -d zh_CN` stdin/file smoke commands successfully.

## Coverage expanded against the task checklist

- Added explicit tests for `因该 -> 应该`, `以经 -> 已经`, `末来 -> 未来`, multiple plausible confusion outputs, and an ambiguous source-character fixture.
- Added tests for equal-score deterministic tie ordering, candidate top-K caps, invalid zero-frequency lexicon records, traditional-character UTF-8 lexicon loading, unknown-name/no-candidate behavior, long repeated input, and repeated-character adversarial input.
- Added bigram tests for `吃苹果` vs `吃平果`, punctuation context reset, unseen-pair smoothing, and contextually valid `北京` / `上海` despite much larger unigram counts for confusable alternatives.
- Added `chinese_confusion_validator`; the loader already validates and imports the UTF-8 TSV records, while the tool provides an explicit standalone validation command.
- Ran the labeled evaluation twice on the exact same synthetic samples. With bigrams: TP=4/FP=0/FN=0, precision=1.00, recall=1.00, clean FPR=0.00, top-1=1.00, top-3=1.00. Without bigrams: TP=4/FP=2/FN=0, precision=0.67, recall=1.00, clean FPR=0.50, top-1=0.75, top-3=1.00. These are intentionally tiny synthetic results only.
- Added explicit hard limits for lexicon words, word length, bigram pairs, and confusion mappings; added tests proving the model-entry limits reject oversized resources rather than silently truncating them.
- The modified subdirectory `Makefile.am` files were parsed successfully by Automake in a minimal temporary Autotools harness. This is a syntax check, not a full Hunspell configure/build.


## Follow-up: main `hunspell` CLI integration

- Follow-up CLI integration: the existing `hunspell` executable dispatches `-d zh_CN` and `-d zh_TW` to the Chinese text-level checker before the legacy `.aff` / `.dic` loader. Existing dictionary modes still use the original code path.
- Chinese models are resolved as `<dictionary>.lexicon` (required), plus optional `<dictionary>.confusions` and `<dictionary>.bigrams`, using the normal Hunspell search path including `DICPATH`. `HUNSPELL_CHINESE_LEXICON`, `HUNSPELL_CHINESE_CONFUSIONS`, and `HUNSPELL_CHINESE_BIGRAMS` provide explicit overrides.
- Added a text-level CLI helper: default diagnostic output includes original byte offsets and suggestions; `-l` lists suspicious spans; `-w` (one-word-per-line input) and `-L` print affected lines. UTF-8 plain text only. Unsupported interactive/pipe/parser/morphology/personal-dictionary modes fail clearly, including an existing default `~/.hunspell_<name>` personal dictionary. The CLI stream reader enforces the 16 MiB per-line limit while reading, before unbounded line allocation.
- Removed the separate `chinese_spellcheck` installed program; the single user-facing executable is `hunspell`. Added a helper test and `make check` end-to-end smoke commands.
- Full checkout verification with the configured Autotools build (C++14): `make` linked the complete `hunspell` executable and all Chinese helper tools; `make check` passed all 195 upstream tests plus the Chinese self-tests and CLI smoke recipes. The `-F`, `-G`, `-r`, `--trace`, parser-format, Ispell-pipe, stemming/analysis, personal-dictionary, and multi-dictionary Chinese mode restrictions were exercised manually and fail with explicit diagnostics.
