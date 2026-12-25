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

/* Build reproducible unigram and adjacent-word bigram TSV files from a
 * UTF-8 tokenized corpus. Each non-empty input line is one sentence; tokens
 * are separated by ASCII whitespace. This tool does not perform segmentation.
 */
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <stdint.h>

namespace {

void increment(uint64_t& value) {
  if (value != UINT64_MAX) ++value;
}

bool valid_utf8(const std::string& text) {
  size_t pos = 0;
  while (pos < text.size()) {
    const unsigned char first = static_cast<unsigned char>(text[pos]);
    size_t width = 0;
    uint32_t cp = 0;
    if (first <= 0x7f) { width = 1; cp = first; }
    else if (first >= 0xc2 && first <= 0xdf) { width = 2; cp = first & 0x1f; }
    else if (first >= 0xe0 && first <= 0xef) { width = 3; cp = first & 0x0f; }
    else if (first >= 0xf0 && first <= 0xf4) { width = 4; cp = first & 0x07; }
    else return false;
    if (pos + width > text.size()) return false;
    for (size_t i = 1; i < width; ++i) {
      const unsigned char c = static_cast<unsigned char>(text[pos + i]);
      if ((c & 0xc0) != 0x80) return false;
      cp = (cp << 6) | (c & 0x3f);
    }
    if ((width == 2 && cp < 0x80) || (width == 3 && cp < 0x800) ||
        (width == 4 && cp < 0x10000) || cp > 0x10ffff ||
        (cp >= 0xd800 && cp <= 0xdfff)) return false;
    pos += width;
  }
  return true;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 4) {
    std::cerr << "Usage: " << argv[0]
              << " TOKENIZED_CORPUS UNIGRAMS.tsv BIGRAMS.tsv\n"
              << "One sentence per line; separate tokens with ASCII whitespace.\n";
    return 2;
  }
  std::ifstream input(argv[1]);
  if (!input) {
    std::cerr << "Cannot open corpus: " << argv[1] << '\n';
    return 1;
  }
  std::map<std::string, uint64_t> unigrams;
  std::map<std::pair<std::string, std::string>, uint64_t> bigrams;
  std::string line;
  size_t line_number = 0;
  while (std::getline(input, line)) {
    ++line_number;
    std::istringstream stream(line);
    std::string previous, token;
    while (stream >> token) {
      if (!valid_utf8(token)) {
        std::cerr << "Invalid UTF-8 token at corpus line " << line_number << '\n';
        return 1;
      }
      increment(unigrams[token]);
      if (!previous.empty()) increment(bigrams[std::make_pair(previous, token)]);
      previous = token;
    }
  }
  if (!input.eof()) {
    std::cerr << "Error reading corpus: " << argv[1] << '\n';
    return 1;
  }
  if (unigrams.empty()) {
    std::cerr << "Corpus contains no tokens.\n";
    return 1;
  }
  std::ofstream unigram_out(argv[2]);
  std::ofstream bigram_out(argv[3]);
  if (!unigram_out || !bigram_out) {
    std::cerr << "Cannot open output model file(s).\n";
    return 1;
  }
  unigram_out << "# HUNSPELL-CN-UNIGRAM 1; generated from tokenized corpus\n";
  for (std::map<std::string, uint64_t>::const_iterator it = unigrams.begin();
       it != unigrams.end(); ++it)
    unigram_out << it->first << '\t' << it->second << '\n';
  bigram_out << "# HUNSPELL-CN-BIGRAM 1; adjacent tokens within each input line\n";
  for (std::map<std::pair<std::string, std::string>, uint64_t>::const_iterator it =
           bigrams.begin(); it != bigrams.end(); ++it)
    bigram_out << it->first.first << '\t' << it->first.second << '\t'
               << it->second << '\n';
  if (!unigram_out || !bigram_out) {
    std::cerr << "Error writing model file(s).\n";
    return 1;
  }
  std::cout << "Wrote " << unigrams.size() << " unigram entries and "
            << bigrams.size() << " bigram entries.\n";
  return 0;
}
