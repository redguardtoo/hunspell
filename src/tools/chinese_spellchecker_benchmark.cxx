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

#include <chrono>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {
typedef std::chrono::steady_clock Clock;
double milliseconds(Clock::duration duration) {
  return std::chrono::duration_cast<std::chrono::duration<double, std::milli> >(
             duration).count();
}
}

int main(int argc, char** argv) {
  if (argc < 3 || argc > 5) {
    std::cerr << "Usage: " << argv[0]
              << " LEXICON.tsv INPUT.txt [CONFUSIONS.tsv|-] [BIGRAMS.tsv|-]\n";
    return 2;
  }
  ChineseSpellChecker checker;
  std::string error;
  Clock::time_point start = Clock::now();
  if (!checker.load_lexicon(argv[1], &error)) {
    std::cerr << error << '\n';
    return 1;
  }
  const double lexicon_ms = milliseconds(Clock::now() - start);
  double confusion_ms = 0.0;
  double bigram_ms = 0.0;
  if (argc >= 4 && std::string(argv[3]) != "-") {
    start = Clock::now();
    if (!checker.load_confusions(argv[3], &error)) {
      std::cerr << error << '\n';
      return 1;
    }
    confusion_ms = milliseconds(Clock::now() - start);
  }
  if (argc >= 5 && std::string(argv[4]) != "-") {
    start = Clock::now();
    if (!checker.load_bigrams(argv[4], &error)) {
      std::cerr << error << '\n';
      return 1;
    }
    bigram_ms = milliseconds(Clock::now() - start);
  }
  std::ifstream input(argv[2], std::ios::binary);
  if (!input) {
    std::cerr << "Cannot open input: " << argv[2] << '\n';
    return 1;
  }
  size_t lines = 0;
  size_t bytes = 0;
  size_t issue_count = 0;
  double check_ms = 0.0;
  std::string line;
  while (std::getline(input, line)) {
    ++lines;
    bytes += line.size();
    std::vector<ChineseSpellCheckerIssue> issues;
    start = Clock::now();
    if (!checker.check(line, issues, &error)) {
      std::cerr << "line " << lines << ": " << error << '\n';
      return 1;
    }
    check_ms += milliseconds(Clock::now() - start);
    issue_count += issues.size();
  }
  if (!input.eof()) {
    std::cerr << "Error reading input.\n";
    return 1;
  }
  const double seconds = check_ms / 1000.0;
  const double mb_per_second = seconds > 0.0
      ? (static_cast<double>(bytes) / (1024.0 * 1024.0)) / seconds : 0.0;
  std::cout << "lexicon_load_ms=" << lexicon_ms << '\n'
            << "confusion_load_ms=" << confusion_ms << '\n'
            << "bigram_load_ms=" << bigram_ms << '\n'
            << "lines=" << lines << " bytes=" << bytes
            << " issues=" << issue_count << '\n'
            << "check_total_ms=" << check_ms
            << " check_avg_ms_per_line="
            << (lines ? check_ms / static_cast<double>(lines) : 0.0)
            << " throughput_mib_per_s=" << mb_per_second << '\n';
  return 0;
}
