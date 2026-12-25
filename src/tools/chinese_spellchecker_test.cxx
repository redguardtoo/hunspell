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

#include "chinese_spellchecker.hxx"

#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace {

bool write_file(const std::string& path, const std::string& contents) {
  std::ofstream out(path.c_str(), std::ios::binary);
  out << contents;
  return out.good();
}

bool require(bool condition, const char* message) {
  if (!condition) std::cerr << "FAIL: " << message << std::endl;
  return condition;
}

}  // namespace

int main() {
  const std::string lexicon_path = "chinese-spellchecker-test.lexicon";
  const std::string confusion_path = "chinese-spellchecker-test.confusions";
  const std::string unigram_path = "chinese-spellchecker-test.unigrams";
  const std::string bigram_path = "chinese-spellchecker-test.bigrams";
  const std::string traditional_path = "chinese-spellchecker-test.traditional";
  const std::string tie_path = "chinese-spellchecker-test.ties";
  const std::string bad_lexicon_path = "chinese-spellchecker-test.bad-lexicon";
  const std::string lexicon =
      "# synthetic test fixture; not a production dictionary\n"
      "我\t1000\n"
      "喜欢\t800\n"
      "吃\t700\n"
      "苹果\t900\n"
      "香蕉\t800\n"
      "平\t5\n"
      "果\t5\n"
      "平果\t1\n"
      "坪果\t1000\n"
      "实在\t500\n"
      "事\t1\n"
      "再\t1\n"
      "应该\t500\n"
      "已经\t500\n"
      "未来\t500\n"
      "是在\t200\n"
      "北京\t300\n"
      "上海\t300\n"
      "在\t500\n"
      "去\t500\n"
      "北景\t10000\n"
      "上嗨\t10000\n"
      "乙乙\t100\n"
      "丙乙\t200\n";
  const std::string confusions =
      "# source<TAB>candidate<TAB>H|V<TAB>cost\n"
      "事\t实\tH\t0\n"
      "再\t在\tH\t0\n"
      "因\t应\tH\t0\n"
      "以\t已\tH\t0\n"
      "末\t未\tV\t0\n"
      "事\t是\tH\t0\n"
      "甲\t乙\tH\t0\n"
      "甲\t丙\tH\t0\n";
  const std::string bigrams =
      "# previous<TAB>next<TAB>count\n"
      "吃\t苹果\t1000\n"
      "吃\t坪果\t1\n"
      "我\t吃\t1000\n"
      "我\t在\t1000\n"
      "在\t北京\t1000\n"
      "在\t北景\t1\n"
      "我\t去\t1000\n"
      "去\t上海\t1000\n"
      "去\t上嗨\t1\n";

  if (!write_file(lexicon_path, lexicon) ||
      !write_file(confusion_path, confusions) ||
      !write_file(bigram_path, bigrams)) {
    std::cerr << "cannot create test fixtures" << std::endl;
    return 1;
  }

  bool ok = true;
  ChineseSpellCheckerOptions options;
  options.minimum_score_gain = 0.1;
  options.max_candidate_windows = 256;

  ChineseSpellChecker unigram_checker(options);
  std::string error;
  ok &= require(unigram_checker.load_lexicon(lexicon_path, &error),
                "load lexicon");
  std::vector<ChineseSpellCheckerIssue> issues;
  const std::string mixed = "Hello，我喜欢吃平果！";
  ok &= require(unigram_checker.check(mixed, issues, &error),
                "check mixed Chinese/ASCII input");
  bool found_offset = false;
  const size_t expected_begin = mixed.find("平果");
  for (size_t i = 0; i < issues.size(); ++i) {
    if (issues[i].original == "平果" && issues[i].begin == expected_begin &&
        issues[i].end == expected_begin + std::string("平果").size())
      found_offset = true;
  }
  ok &= require(found_offset, "issue preserves exact UTF-8 byte offsets");
  issues.clear();
  ok &= require(unigram_checker.check("我喜欢吃苹菓", issues, &error),
                "explicit synthetic 苹菓 example");
  bool found_pingguo = false;
  for (size_t i = 0; i < issues.size(); ++i) {
    if (issues[i].original == "苹菓" && !issues[i].suggestions.empty() &&
        issues[i].suggestions[0].word == "苹果")
      found_pingguo = true;
  }
  ok &= require(found_pingguo, "苹菓 is corrected to 苹果 in the synthetic fixture");
  issues.clear();
  ok &= require(unigram_checker.check("我喜欢吃苹果果", issues, &error),
                "extra-character candidate check");
  bool found_extra_char = false;
  for (size_t i = 0; i < issues.size(); ++i) {
    if (issues[i].original == "苹果果" && !issues[i].suggestions.empty() &&
        issues[i].suggestions[0].word == "苹果")
      found_extra_char = true;
  }
  ok &= require(found_extra_char, "bounded deletion candidate is generated");
  issues.clear();
  ok &= require(unigram_checker.check("", issues, &error) && issues.empty(),
                "empty input produces no issues");
  issues.clear();
  ok &= require(unigram_checker.check("我喜欢吃苹果", issues, &error) &&
                    issues.empty(),
                "common clean phrase is not flagged by the synthetic fixture");
  issues.clear();
  ok &= require(write_file(traditional_path, "蘋果\t100\n"),
                "write traditional Chinese fixture");
  ChineseSpellChecker traditional_checker(options);
  ok &= require(traditional_checker.load_lexicon(traditional_path, &error),
                "load traditional Chinese lexicon");
  issues.clear();
  ok &= require(traditional_checker.check("蘋果", issues, &error) && issues.empty(),
                "traditional Chinese word is accepted from the UTF-8 lexicon");
  issues.clear();
  ok &= require(unigram_checker.check("张三龘龘", issues, &error) && issues.empty(),
                "unknown names and unrelated unknown characters do not invent suggestions");
  ok &= require(!unigram_checker.check(std::string("\xff", 1), issues, &error),
                "reject malformed UTF-8");

  // Without a bigram model, unigram frequency prefers 坪果 (1000) to 苹果 (900).
  issues.clear();
  ok &= require(unigram_checker.check("我吃平果", issues, &error),
                "unigram correction check");
  bool unigram_prefers_peng = false;
  for (size_t i = 0; i < issues.size(); ++i) {
    if (issues[i].original == "平果" && !issues[i].suggestions.empty())
      unigram_prefers_peng = issues[i].suggestions[0].word == "坪果";
  }
  ok &= require(unigram_prefers_peng,
                "unigram-only ranking follows word frequency");

  ok &= require(write_file(tie_path, "平果\t100\n苹菓\t100\n"),
                "write equal-frequency candidate fixture");
  ChineseSpellChecker tie_checker(options);
  ok &= require(tie_checker.load_lexicon(tie_path, &error),
                "load equal-frequency candidate fixture");
  issues.clear();
  ok &= require(tie_checker.check("平菓", issues, &error),
                "equal-frequency candidate check");
  bool deterministic_tie_order = false;
  for (size_t i = 0; i < issues.size(); ++i) {
    if (issues[i].original == "平菓" && issues[i].suggestions.size() >= 2)
      deterministic_tie_order = issues[i].suggestions[0].word == "平果" &&
                                issues[i].suggestions[1].word == "苹菓";
  }
  ok &= require(deterministic_tie_order,
                "equal-score candidates use deterministic lexical tie-breaking");
  ok &= require(write_file(bad_lexicon_path, "苹果\t0\n"),
                "write malformed lexicon fixture");
  ChineseSpellChecker bad_checker(options);
  ok &= require(!bad_checker.load_lexicon(bad_lexicon_path, &error) &&
                    !error.empty(),
                "invalid non-positive dictionary counts are rejected explicitly");

  ChineseSpellCheckerOptions bounded_model_options = options;
  bounded_model_options.max_lexicon_entries = 1;
  ChineseSpellChecker bounded_lexicon_checker(bounded_model_options);
  ok &= require(!bounded_lexicon_checker.load_lexicon(lexicon_path, &error),
                "lexicon entry-count limit is enforced");
  bounded_model_options = options;
  bounded_model_options.max_bigram_entries = 1;
  ChineseSpellChecker bounded_bigram_checker(bounded_model_options);
  ok &= require(bounded_bigram_checker.load_lexicon(lexicon_path, &error),
                "load bounded bigram lexicon");
  ok &= require(!bounded_bigram_checker.load_bigrams(bigram_path, &error),
                "bigram pair-count limit is enforced");
  bounded_model_options = options;
  bounded_model_options.max_confusion_entries = 1;
  ChineseSpellChecker bounded_confusion_checker(bounded_model_options);
  ok &= require(!bounded_confusion_checker.load_confusions(confusion_path, &error),
                "confusion mapping-count limit is enforced");

  ChineseSpellChecker bigram_checker(options);
  ok &= require(bigram_checker.load_lexicon(lexicon_path, &error),
                "load second lexicon");
  ok &= require(bigram_checker.load_bigrams(bigram_path, &error),
                "load bigram model");
  ok &= require(bigram_checker.has_bigrams(), "bigram model is active");
  issues.clear();
  ok &= require(bigram_checker.check("我吃平果", issues, &error),
                "bigram correction check");
  bool bigram_prefers_apple = false;
  for (size_t i = 0; i < issues.size(); ++i) {
    if (issues[i].original == "平果" && !issues[i].suggestions.empty())
      bigram_prefers_apple = issues[i].suggestions[0].word == "苹果";
  }
  ok &= require(bigram_prefers_apple,
                "bigram context changes ranking relative to unigram");

  issues.clear();
  ok &= require(bigram_checker.check("我喜欢吃平果", issues, &error),
                "explicit 吃苹果 versus 吃平果 context check");
  bool found_context_correction = false;
  for (size_t i = 0; i < issues.size(); ++i) {
    if (issues[i].original == "平果" && !issues[i].suggestions.empty() &&
        issues[i].suggestions[0].word == "苹果")
      found_context_correction = true;
  }
  ok &= require(found_context_correction,
                "吃苹果 context corrects known-word typo 吃平果");

  issues.clear();
  ok &= require(bigram_checker.check("我吃，平果", issues, &error),
                "punctuation resets bigram context");
  bool reset_to_unigram = false;
  for (size_t i = 0; i < issues.size(); ++i) {
    if (issues[i].original == "平果" && !issues[i].suggestions.empty() &&
        issues[i].suggestions[0].word == "坪果")
      reset_to_unigram = true;
  }
  ok &= require(reset_to_unigram,
                "candidate ranking after punctuation uses no preceding bigram context");

  issues.clear();
  ok &= require(bigram_checker.check("我在北京，我去上海", issues, &error) &&
                    issues.empty(),
                "valid alternatives 北京 and 上海 are protected by context");
  issues.clear();
  ok &= require(bigram_checker.check("我吃香蕉", issues, &error) &&
                    issues.empty(),
                "unseen bigram pair is smoothed rather than treated as impossible");

  ChineseSpellCheckerOptions capped_options = options;
  capped_options.max_candidates = 1;
  ChineseSpellChecker capped_checker(capped_options);
  ok &= require(capped_checker.load_lexicon(lexicon_path, &error),
                "load candidate-cap lexicon");
  issues.clear();
  ok &= require(capped_checker.check("苹菓", issues, &error),
                "candidate-cap check");
  bool capped_issue_found = false;
  for (size_t i = 0; i < issues.size(); ++i) {
    capped_issue_found = true;
    ok &= require(issues[i].suggestions.size() <= 1,
                  "candidate count respects configured top-K cap");
  }
  ok &= require(capped_issue_found, "candidate-cap fixture actually produces an issue");

  std::string long_clean;
  for (size_t i = 0; i < 200; ++i) long_clean += "我在北京。";
  issues.clear();
  ok &= require(bigram_checker.check(long_clean, issues, &error) && issues.empty(),
                "long mixed-sentence input remains bounded and clean");
  std::string repeated_characters;
  for (size_t i = 0; i < 500; ++i) repeated_characters += "哈哈";
  issues.clear();
  ok &= require(bigram_checker.check(repeated_characters, issues, &error),
                "repeated-character adversarial input remains bounded");

  ChineseSpellCheckerOptions confusion_options = options;
  confusion_options.max_edit_distance = 0;
  ChineseSpellChecker confusion_checker(confusion_options);
  ok &= require(confusion_checker.load_lexicon(lexicon_path, &error),
                "load confusion-test lexicon");
  issues.clear();
  ok &= require(confusion_checker.check("事再", issues, &error) && issues.empty(),
                "without confusion data, distance-zero checker has no candidate");
  ok &= require(confusion_checker.load_confusions(confusion_path, &error),
                "load homophone and visual confusion table");
  ok &= require(confusion_checker.has_confusions(), "confusion table is active");
  issues.clear();
  ok &= require(confusion_checker.check("因该，以经，末来，事再，甲乙", issues, &error),
                "homophone and visual confusion examples");
  const std::pair<std::string, std::string> expected_confusions[] = {
      std::make_pair(std::string("因该"), std::string("应该")),
      std::make_pair(std::string("以经"), std::string("已经")),
      std::make_pair(std::string("末来"), std::string("未来")),
      std::make_pair(std::string("事再"), std::string("实在"))};
  for (size_t expected = 0;
       expected < sizeof(expected_confusions) / sizeof(expected_confusions[0]);
       ++expected) {
    bool found = false;
    for (size_t i = 0; i < issues.size(); ++i) {
      if (issues[i].original == expected_confusions[expected].first &&
          !issues[i].suggestions.empty() &&
          issues[i].suggestions[0].word == expected_confusions[expected].second)
        found = true;
    }
    ok &= require(found, "confusion mapping produces its frequency-ranked correction");
  }
  bool multiple_confusion_candidates = false;
  for (size_t i = 0; i < issues.size(); ++i) {
    if (issues[i].original == "事再") {
      bool has_shizai = false, has_shizai_alt = false;
      for (size_t j = 0; j < issues[i].suggestions.size(); ++j) {
        if (issues[i].suggestions[j].word == "实在") has_shizai = true;
        if (issues[i].suggestions[j].word == "是在") has_shizai_alt = true;
      }
      multiple_confusion_candidates = has_shizai && has_shizai_alt;
    }
  }
  ok &= require(multiple_confusion_candidates,
                "multiple plausible confusion candidates are retained");
  bool ambiguous_char_candidates = false;
  for (size_t i = 0; i < issues.size(); ++i) {
    if (issues[i].original == "甲乙") {
      bool has_a = false, has_b = false;
      for (size_t j = 0; j < issues[i].suggestions.size(); ++j) {
        if (issues[i].suggestions[j].word == "乙乙") has_a = true;
        if (issues[i].suggestions[j].word == "丙乙") has_b = true;
      }
      ambiguous_char_candidates = has_a && has_b;
    }
  }
  ok &= require(ambiguous_char_candidates,
                "ambiguous source characters can produce multiple candidates");

  std::remove(lexicon_path.c_str());
  std::remove(confusion_path.c_str());
  std::remove(unigram_path.c_str());
  std::remove(bigram_path.c_str());
  std::remove(traditional_path.c_str());
  std::remove(tie_path.c_str());
  std::remove(bad_lexicon_path.c_str());
  if (!ok) return 1;
  std::cout << "Chinese spell checker tests passed" << std::endl;
  return 0;
}
