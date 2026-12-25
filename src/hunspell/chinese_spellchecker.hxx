/* ***** BEGIN LICENSE BLOCK *****
 * Version: MPL 1.1/GPL 2.0/LGPL 2.1
 *
 * Copyright (C) 2026
 *
 * The contents of this file are subject to the Mozilla Public License Version
 * 1.1 (the "License"); you may not use this file except in compliance with
 * the License. You may obtain a copy of the License at
 * http://www.mozilla.org/MPL/
 *
 * Software distributed under the License is distributed on an "AS IS" basis,
 * WITHOUT WARRANTY OF ANY KIND, either express or implied. See the License
 * for the specific language governing rights and limitations under the
 * License.
 *
 * Hunspell is based on MySpell which is Copyright (C) 2002 Kevin Hendricks.
 *
 * Contributor(s): David Einstein, Davide Prina, Giuseppe Modugno,
 * Gianluca Turconi, Simon Brouwer, Noll János, Bíró Árpád,
 * Goldman Eleonóra, Sarlós Tamás, Bencsáth Boldizsár, Halácsy Péter,
 * Dvornik László, Gefferth András, Nagy Viktor, Varga Dániel, Chris Halls,
 * Rene Engelhard, Bram Moolenaar, Dafydd Jones, Harri Pitkänen
 *
 * Alternatively, the contents of this file may be used under the terms of
 * either the GNU General Public License Version 2 or later (the "GPL"), or
 * the GNU Lesser General Public License Version 2.1 or later (the "LGPL"),
 * in which case the provisions of the GPL or the LGPL are applicable instead
 * of those above. If you wish to allow use of your version of this file only
 * under the terms of either the GPL or the LGPL, and not to allow others to
 * use your version of this file under the terms of the MPL, indicate your
 * decision by deleting the provisions above and replace them with the notice
 * and other provisions required by the GPL or the LGPL. If you do not delete
 * the provisions above, a recipient may use your version of this file under
 * the terms of any one of the MPL, the GPL or the LGPL.
 *
 * ***** END LICENSE BLOCK ***** */

#ifndef HUNSPELL_CHINESE_SPELLCHECKER_HXX_
#define HUNSPELL_CHINESE_SPELLCHECKER_HXX_

#include "hunvisapi.h"

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

/** Options for the optional, UTF-8-only Chinese text checker.
 *
 * The checker is independent of Hunspell's affix dictionaries. It consumes
 * explicit frequency and confusion resources and never changes Hunspell's
 * existing spell() or suggest() semantics.
 */
struct LIBHUNSPELL_DLL_EXPORTED ChineseSpellCheckerOptions {
  ChineseSpellCheckerOptions();

  size_t max_input_bytes;              // Hard-capped at 16 MiB.
  size_t max_han_run_codepoints;       // Hard-capped at 16384.
  size_t max_token_codepoints;         // Hard-capped at 64.
  size_t max_span_tokens;              // Adjacent tokens; hard-capped at 4.
  size_t max_candidate_windows;        // Per Han run; hard-capped at 4096.
  size_t max_candidates;               // Suggestions per issue; hard-capped at 64.
  size_t max_lexicon_entries;          // Hard-capped at 1,000,000 words.
  size_t max_bigram_entries;           // Hard-capped at 4,000,000 pairs.
  size_t max_confusion_entries;        // Hard-capped at 200,000 mappings.
  size_t max_confusion_edits;          // Hard-capped at 2 substitutions.
  int max_edit_distance;               // Unicode-code-point Levenshtein; hard cap 2.
  double minimum_score_gain;           // Minimum gain over unchanged segmentation.
  double edit_penalty;                 // Penalty per Levenshtein edit.
  double whole_token_drop_probability_threshold;  // Suppress dropping common tokens.
  double bigram_weight;                // Log-score interpolation weight [0, 1].
  double bigram_interpolation;          // Conditional/unigram probability mix [0, 1].
  double smoothing;                    // Additive count smoothing alpha.
};

struct ChineseSpellCheckerSuggestion {
  std::string word;
  // Score gain over the unchanged hypothesis, after configured penalties.
  double score;
  // Unicode-code-point Levenshtein distance; -1 means confusion-table-only.
  int edit_distance;
};

struct ChineseSpellCheckerIssue {
  // Half-open byte offsets into the original UTF-8 input.
  size_t begin;
  size_t end;
  std::string original;
  std::vector<ChineseSpellCheckerSuggestion> suggestions;
  double score_gain;
};

class LIBHUNSPELL_DLL_EXPORTED ChineseSpellChecker {
 public:
  explicit ChineseSpellChecker(
      const ChineseSpellCheckerOptions& options = ChineseSpellCheckerOptions());
  ChineseSpellChecker(const ChineseSpellChecker&) = delete;
  ChineseSpellChecker& operator=(const ChineseSpellChecker&) = delete;
  ~ChineseSpellChecker();

  /** Load UTF-8 lexicon rows: word<TAB>positive-frequency. */
  bool load_lexicon(const std::string& path, std::string* error = nullptr);

  /** Load confusion rows: source-char<TAB>candidate-char<TAB>H|V[<TAB>cost]. */
  bool load_confusions(const std::string& path, std::string* error = nullptr);

  /** Load word bigram rows: previous-word<TAB>next-word<TAB>positive-count.
   * The lexicon must be loaded first. */
  bool load_bigrams(const std::string& path, std::string* error = nullptr);

  /** Check UTF-8 text. Returns false for invalid UTF-8, missing lexicon, or
   * resource-limit violations. Issues refer to original byte offsets. */
  bool check(const std::string& text,
             std::vector<ChineseSpellCheckerIssue>& issues,
             std::string* error = nullptr) const;

  bool has_lexicon() const;
  bool has_confusions() const;
  bool has_bigrams() const;

 private:
  class Impl;
  std::unique_ptr<Impl> m_impl;
};

#endif  // HUNSPELL_CHINESE_SPELLCHECKER_HXX_
