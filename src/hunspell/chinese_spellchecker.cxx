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

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <map>
#include <memory>
#include <sstream>
#include <set>
#include <stdint.h>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace {

struct CodePoint {
  uint32_t value;
  size_t begin;
  size_t end;
};

bool decode_one(const std::string& s, size_t pos, uint32_t& cp, size_t& end) {
  if (pos >= s.size())
    return false;
  const unsigned char c0 = static_cast<unsigned char>(s[pos]);
  size_t n = 0;
  uint32_t value = 0;
  if (c0 <= 0x7f) {
    n = 1;
    value = c0;
  } else if (c0 >= 0xc2 && c0 <= 0xdf) {
    n = 2;
    value = c0 & 0x1f;
  } else if (c0 >= 0xe0 && c0 <= 0xef) {
    n = 3;
    value = c0 & 0x0f;
  } else if (c0 >= 0xf0 && c0 <= 0xf4) {
    n = 4;
    value = c0 & 0x07;
  } else {
    return false;
  }
  if (pos + n > s.size())
    return false;
  for (size_t i = 1; i < n; ++i) {
    const unsigned char c = static_cast<unsigned char>(s[pos + i]);
    if ((c & 0xc0) != 0x80)
      return false;
    value = (value << 6) | (c & 0x3f);
  }
  if ((n == 2 && value < 0x80) || (n == 3 && value < 0x800) ||
      (n == 4 && value < 0x10000) || value > 0x10ffff ||
      (value >= 0xd800 && value <= 0xdfff))
    return false;
  cp = value;
  end = pos + n;
  return true;
}

bool decode_utf8(const std::string& s, std::vector<CodePoint>& out) {
  out.clear();
  size_t pos = 0;
  while (pos < s.size()) {
    uint32_t cp = 0;
    size_t end = pos;
    if (!decode_one(s, pos, cp, end))
      return false;
    CodePoint item;
    item.value = cp;
    item.begin = pos;
    item.end = end;
    out.push_back(item);
    pos = end;
  }
  return true;
}

size_t utf8_width(unsigned char c) {
  if (c <= 0x7f) return 1;
  if (c >= 0xc2 && c <= 0xdf) return 2;
  if (c >= 0xe0 && c <= 0xef) return 3;
  if (c >= 0xf0 && c <= 0xf4) return 4;
  return 0;
}

void append_utf8(uint32_t cp, std::string& out) {
  if (cp <= 0x7f) {
    out.push_back(static_cast<char>(cp));
  } else if (cp <= 0x7ff) {
    out.push_back(static_cast<char>(0xc0 | (cp >> 6)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
  } else if (cp <= 0xffff) {
    out.push_back(static_cast<char>(0xe0 | (cp >> 12)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3f)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
  } else {
    out.push_back(static_cast<char>(0xf0 | (cp >> 18)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3f)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3f)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
  }
}

bool is_han(uint32_t cp) {
  return (cp >= 0x3400 && cp <= 0x4dbf) ||
         (cp >= 0x4e00 && cp <= 0x9fff) ||
         (cp >= 0xf900 && cp <= 0xfaff) ||
         (cp >= 0x20000 && cp <= 0x2fa1f) ||
         (cp >= 0x30000 && cp <= 0x323af);
}

std::vector<std::string> split_tabs(const std::string& line) {
  std::vector<std::string> fields;
  size_t start = 0;
  for (;;) {
    size_t pos = line.find('\t', start);
    if (pos == std::string::npos) {
      fields.push_back(line.substr(start));
      break;
    }
    fields.push_back(line.substr(start, pos - start));
    start = pos + 1;
  }
  return fields;
}

bool has_ascii_whitespace(const std::string& text) {
  for (size_t i = 0; i < text.size(); ++i) {
    const unsigned char c = static_cast<unsigned char>(text[i]);
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n' ||
        c == '\v' || c == '\f')
      return true;
  }
  return false;
}

bool parse_positive_count(const std::string& text, uint64_t& value) {
  if (text.empty()) return false;
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] < '0' || text[i] > '9') return false;
  }
  errno = 0;
  char* end = nullptr;
  unsigned long long parsed = std::strtoull(text.c_str(), &end, 10);
  if (errno || !end || *end != '\0' || parsed == 0)
    return false;
  value = static_cast<uint64_t>(parsed);
  return true;
}

bool parse_nonnegative_double(const std::string& text, double& value) {
  if (text.empty()) return false;
  errno = 0;
  char* end = nullptr;
  value = std::strtod(text.c_str(), &end);
  return !errno && end && *end == '\0' && std::isfinite(value) && value >= 0.0;
}

uint64_t pair_key(uint32_t left, uint32_t right) {
  return (static_cast<uint64_t>(left) << 32) | right;
}

}  // namespace

ChineseSpellCheckerOptions::ChineseSpellCheckerOptions()
    : max_input_bytes(1024 * 1024),
      max_han_run_codepoints(4096),
      max_token_codepoints(24),
      max_span_tokens(3),
      max_candidate_windows(128),
      max_candidates(8),
      max_lexicon_entries(500000),
      max_bigram_entries(2000000),
      max_confusion_entries(100000),
      max_confusion_edits(2),
      max_edit_distance(1),
      minimum_score_gain(1.5),
      edit_penalty(0.35),
      whole_token_drop_probability_threshold(0.02),
      bigram_weight(1.0),
      bigram_interpolation(0.75),
      smoothing(0.1) {}

class ChineseSpellChecker::Impl {
 public:
  struct TrieNode {
    std::map<unsigned char, size_t> children;
    uint32_t word_id;
    TrieNode() : word_id(0) {}
  };

  struct Word {
    std::string text;
    uint64_t frequency;
  };

  struct Token {
    size_t begin;
    size_t end;
    int word_id;
    std::string text;
  };

  struct Candidate {
    uint32_t word_id;
    int distance;
    double extra_cost;
  };

  struct Confusion {
    uint32_t replacement;
    double cost;
  };

  explicit Impl(const ChineseSpellCheckerOptions& opts)
      : options(opts), total_frequency(0), has_bigram_model(false) {
    if (options.max_input_bytes == 0) options.max_input_bytes = 1024 * 1024;
    if (options.max_input_bytes > 16 * 1024 * 1024)
      options.max_input_bytes = 16 * 1024 * 1024;
    if (options.max_han_run_codepoints == 0) options.max_han_run_codepoints = 4096;
    if (options.max_han_run_codepoints > 16384) options.max_han_run_codepoints = 16384;
    if (options.max_token_codepoints == 0) options.max_token_codepoints = 24;
    if (options.max_token_codepoints > 64) options.max_token_codepoints = 64;
    if (options.max_span_tokens == 0) options.max_span_tokens = 1;
    if (options.max_span_tokens > 4) options.max_span_tokens = 4;
    if (options.max_candidate_windows == 0) options.max_candidate_windows = 1;
    if (options.max_candidate_windows > 4096) options.max_candidate_windows = 4096;
    if (options.max_candidates == 0) options.max_candidates = 1;
    if (options.max_candidates > 64) options.max_candidates = 64;
    if (options.max_lexicon_entries == 0) options.max_lexicon_entries = 1;
    if (options.max_lexicon_entries > 1000000) options.max_lexicon_entries = 1000000;
    if (options.max_bigram_entries == 0) options.max_bigram_entries = 1;
    if (options.max_bigram_entries > 4000000) options.max_bigram_entries = 4000000;
    if (options.max_confusion_entries == 0) options.max_confusion_entries = 1;
    if (options.max_confusion_entries > 200000) options.max_confusion_entries = 200000;
    if (options.max_confusion_edits > 2) options.max_confusion_edits = 2;
    if (options.max_edit_distance < 0) options.max_edit_distance = 0;
    if (options.max_edit_distance > 2) options.max_edit_distance = 2;
    if (!(options.smoothing > 0.0) || !std::isfinite(options.smoothing))
      options.smoothing = 0.1;
    if (!std::isfinite(options.minimum_score_gain)) options.minimum_score_gain = 1.5;
    if (!(options.edit_penalty >= 0.0) || !std::isfinite(options.edit_penalty))
      options.edit_penalty = 0.35;
    if (!(options.whole_token_drop_probability_threshold >= 0.0) ||
        !std::isfinite(options.whole_token_drop_probability_threshold))
      options.whole_token_drop_probability_threshold = 0.02;
    if (!(options.bigram_weight >= 0.0) || !std::isfinite(options.bigram_weight))
      options.bigram_weight = 1.0;
    if (!std::isfinite(options.bigram_interpolation))
      options.bigram_interpolation = 0.75;
    options.bigram_interpolation = std::max(0.0, std::min(1.0,
                                                options.bigram_interpolation));
    options.bigram_weight = std::max(0.0, std::min(1.0, options.bigram_weight));
    trie.push_back(TrieNode());
  }

  ChineseSpellCheckerOptions options;
  std::vector<TrieNode> trie;
  std::vector<Word> words;  // ID 0 is reserved for the root / unknown.
  std::unordered_map<std::string, uint32_t> word_ids;
  std::unordered_map<uint64_t, uint64_t> bigram_counts;
  std::unordered_map<uint32_t, uint64_t> bigram_left_totals;
  std::unordered_map<uint32_t, std::vector<Confusion> > confusions;
  double total_frequency;
  bool has_bigram_model;

  bool lookup(const std::string& word, uint32_t& id) const {
    size_t node = 0;
    for (size_t i = 0; i < word.size(); ++i) {
      std::map<unsigned char, size_t>::const_iterator it =
          trie[node].children.find(static_cast<unsigned char>(word[i]));
      if (it == trie[node].children.end()) return false;
      node = it->second;
    }
    if (trie[node].word_id == 0) return false;
    id = trie[node].word_id;
    return true;
  }

  double unigram_probability(int id) const {
    if (id <= 0 || static_cast<size_t>(id) >= words.size())
      return std::exp(-12.0);
    const double alpha = options.smoothing;
    const double vocab = static_cast<double>(words.size() - 1);
    return (static_cast<double>(words[id].frequency) + alpha) /
           (total_frequency + alpha * vocab);
  }

  double unigram_log(int id) const {
    return std::log(unigram_probability(id));
  }

  double bigram_log(int left, int right) const {
    if (right <= 0)
      return -12.0;
    if (!has_bigram_model)
      return 0.0;
    const double p_unigram = unigram_probability(right);
    if (left <= 0 || static_cast<size_t>(left) >= words.size())
      return std::log(p_unigram);
    const uint64_t key = pair_key(static_cast<uint32_t>(left),
                                  static_cast<uint32_t>(right));
    std::unordered_map<uint64_t, uint64_t>::const_iterator count_it =
        bigram_counts.find(key);
    std::unordered_map<uint32_t, uint64_t>::const_iterator total_it =
        bigram_left_totals.find(static_cast<uint32_t>(left));
    const double count = count_it == bigram_counts.end() ? 0.0 : count_it->second;
    const double left_total = total_it == bigram_left_totals.end()
                                  ? 0.0 : total_it->second;
    const double alpha = options.smoothing;
    const double vocab = static_cast<double>(words.size() - 1);
    const double p_conditional = (count + alpha) /
                                 (left_total + alpha * vocab);
    const double lambda = options.bigram_interpolation;
    const double probability = lambda * p_conditional +
                               (1.0 - lambda) * p_unigram;
    return std::log(probability > 0.0 ? probability : p_unigram);
  }

  double transition_log(int previous, int current) const {
    const double unigram = unigram_log(current);
    if (!has_bigram_model || previous <= 0)
      return unigram;
    const double bigram = bigram_log(previous, current);
    return (1.0 - options.bigram_weight) * unigram +
           options.bigram_weight * bigram;
  }

  double sequence_score(const std::vector<int>& ids, int previous,
                        int next) const {
    if (ids.empty()) return 0.0;
    double score = 0.0;
    for (size_t i = 0; i < ids.size(); ++i) {
      const int left = i == 0 ? previous : ids[i - 1];
      score += transition_log(left, ids[i]);
    }
    if (next != 0)
      score += transition_log(ids.back(), next);
    return score;
  }

  bool load_lexicon(const std::string& path, std::string* error) {
    if (error) error->clear();
    std::ifstream input(path.c_str());
    if (!input) {
      if (error) *error = "cannot open lexicon: " + path;
      return false;
    }
    std::map<std::string, uint64_t> entries;
    std::string line;
    size_t line_number = 0;
    while (std::getline(input, line)) {
      ++line_number;
      if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
      if (line.empty() || line[0] == '#') continue;
      std::vector<std::string> fields = split_tabs(line);
      uint64_t frequency = 0;
      std::vector<CodePoint> cps;
      if (fields.size() != 2 || fields[0].empty() ||
          has_ascii_whitespace(fields[0]) ||
          !parse_positive_count(fields[1], frequency) ||
          !decode_utf8(fields[0], cps) ||
          cps.size() > options.max_token_codepoints) {
        if (error) {
          std::ostringstream message;
          message << "invalid lexicon record at line " << line_number;
          *error = message.str();
        }
        return false;
      }
      if (entries.find(fields[0]) == entries.end() &&
          entries.size() >= options.max_lexicon_entries) {
        if (error) *error = "lexicon exceeds configured word-count limit";
        return false;
      }
      uint64_t& current = entries[fields[0]];
      if (std::numeric_limits<uint64_t>::max() - current < frequency)
        current = std::numeric_limits<uint64_t>::max();
      else
        current += frequency;
    }
    if (!input.eof()) {
      if (error) *error = "error while reading lexicon: " + path;
      return false;
    }
    if (entries.empty()) {
      if (error) *error = "lexicon contains no entries: " + path;
      return false;
    }

    std::vector<TrieNode> new_trie(1);
    std::vector<Word> new_words(1);
    std::unordered_map<std::string, uint32_t> new_ids;
    double new_total = 0.0;
    for (std::map<std::string, uint64_t>::const_iterator it = entries.begin();
         it != entries.end(); ++it) {
      const uint32_t id = static_cast<uint32_t>(new_words.size());
      Word word;
      word.text = it->first;
      word.frequency = it->second;
      new_words.push_back(word);
      new_ids[word.text] = id;
      new_total += static_cast<double>(word.frequency);
      size_t node = 0;
      for (size_t i = 0; i < word.text.size(); ++i) {
        const unsigned char byte = static_cast<unsigned char>(word.text[i]);
        std::map<unsigned char, size_t>::iterator child =
            new_trie[node].children.find(byte);
        if (child == new_trie[node].children.end()) {
          const size_t next = new_trie.size();
          new_trie.push_back(TrieNode());
          new_trie[node].children[byte] = next;
          node = next;
        } else {
          node = child->second;
        }
      }
      new_trie[node].word_id = id;
    }
    trie.swap(new_trie);
    words.swap(new_words);
    word_ids.swap(new_ids);
    total_frequency = new_total;
    bigram_counts.clear();
    bigram_left_totals.clear();
    has_bigram_model = false;
    return true;
  }

  bool load_confusions(const std::string& path, std::string* error) {
    if (error) error->clear();
    std::ifstream input(path.c_str());
    if (!input) {
      if (error) *error = "cannot open confusion file: " + path;
      return false;
    }
    std::unordered_map<uint32_t, std::vector<Confusion> > loaded;
    std::string line;
    size_t line_number = 0;
    size_t mapping_count = 0;
    while (std::getline(input, line)) {
      ++line_number;
      if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
      if (line.empty() || line[0] == '#') continue;
      if (++mapping_count > options.max_confusion_entries) {
        if (error) *error = "confusion table exceeds configured mapping-count limit";
        return false;
      }
      std::vector<std::string> fields = split_tabs(line);
      std::vector<CodePoint> source, target;
      double cost = 0.0;
      if ((fields.size() != 3 && fields.size() != 4) ||
          !decode_utf8(fields[0], source) || source.size() != 1 ||
          !decode_utf8(fields[1], target) || target.size() != 1 ||
          !is_han(source[0].value) || !is_han(target[0].value) ||
          (fields[2] != "H" && fields[2] != "V") ||
          (fields.size() == 4 && !parse_nonnegative_double(fields[3], cost))) {
        if (error) {
          std::ostringstream message;
          message << "invalid confusion record at line " << line_number;
          *error = message.str();
        }
        return false;
      }
      Confusion item;
      item.replacement = target[0].value;
      item.cost = cost;
      loaded[source[0].value].push_back(item);
    }
    if (!input.eof()) {
      if (error) *error = "error while reading confusion file: " + path;
      return false;
    }
    confusions.swap(loaded);
    return true;
  }

  bool load_bigrams(const std::string& path, std::string* error) {
    if (error) error->clear();
    if (words.size() <= 1) {
      if (error) *error = "load the lexicon before loading bigrams";
      return false;
    }
    std::ifstream input(path.c_str());
    if (!input) {
      if (error) *error = "cannot open bigram file: " + path;
      return false;
    }
    std::unordered_map<uint64_t, uint64_t> counts;
    std::unordered_map<uint32_t, uint64_t> left_totals;
    std::string line;
    size_t line_number = 0;
    while (std::getline(input, line)) {
      ++line_number;
      if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
      if (line.empty() || line[0] == '#') continue;
      std::vector<std::string> fields = split_tabs(line);
      uint64_t count = 0;
      std::unordered_map<std::string, uint32_t>::const_iterator left, right;
      if (fields.size() != 3 ||
          (left = word_ids.find(fields[0])) == word_ids.end() ||
          (right = word_ids.find(fields[1])) == word_ids.end() ||
          !parse_positive_count(fields[2], count)) {
        if (error) {
          std::ostringstream message;
          message << "invalid or unknown-word bigram record at line " << line_number;
          *error = message.str();
        }
        return false;
      }
      const uint64_t key = pair_key(left->second, right->second);
      if (counts.find(key) == counts.end() &&
          counts.size() >= options.max_bigram_entries) {
        if (error) *error = "bigram model exceeds configured pair-count limit";
        return false;
      }
      uint64_t& old_count = counts[key];
      uint64_t& old_total = left_totals[left->second];
      old_count = (std::numeric_limits<uint64_t>::max() - old_count < count)
                      ? std::numeric_limits<uint64_t>::max() : old_count + count;
      old_total = (std::numeric_limits<uint64_t>::max() - old_total < count)
                      ? std::numeric_limits<uint64_t>::max() : old_total + count;
    }
    if (!input.eof()) {
      if (error) *error = "error while reading bigram file: " + path;
      return false;
    }
    bigram_counts.swap(counts);
    bigram_left_totals.swap(left_totals);
    has_bigram_model = !bigram_counts.empty();
    return true;
  }

  struct CPChild {
    uint32_t cp;
    size_t node;
    std::string bytes;
  };

  void collect_child_bytes(size_t node, const std::string& prefix,
                           size_t expected, std::vector<CPChild>& result) const {
    if (prefix.size() == expected) {
      uint32_t cp = 0;
      size_t end = 0;
      if (decode_one(prefix, 0, cp, end) && end == prefix.size()) {
        CPChild item;
        item.cp = cp;
        item.node = node;
        item.bytes = prefix;
        result.push_back(item);
      }
      return;
    }
    for (std::map<unsigned char, size_t>::const_iterator it =
             trie[node].children.begin(); it != trie[node].children.end(); ++it) {
      std::string next_prefix(prefix);
      next_prefix.push_back(static_cast<char>(it->first));
      collect_child_bytes(it->second, next_prefix, expected, result);
    }
  }

  std::vector<CPChild> codepoint_children(size_t node) const {
    std::vector<CPChild> result;
    for (std::map<unsigned char, size_t>::const_iterator it =
             trie[node].children.begin(); it != trie[node].children.end(); ++it) {
      const size_t width = utf8_width(it->first);
      if (width == 0) continue;
      std::string prefix(1, static_cast<char>(it->first));
      collect_child_bytes(it->second, prefix, width, result);
    }
    return result;
  }

  void fuzzy_dfs(size_t node, const std::vector<uint32_t>& query,
                 const std::vector<int>& row, int max_distance,
                 size_t max_depth, std::string& candidate,
                 std::vector<Candidate>& result, size_t& visits) const {
    if (++visits > 20000 || candidate.size() >= max_depth * 4 + 4)
      return;
    const size_t candidate_limit = options.max_candidates * 32 + 32;
    if (trie[node].word_id != 0 && row.back() <= max_distance) {
      Candidate item;
      item.word_id = trie[node].word_id;
      item.distance = row.back();
      item.extra_cost = 0.0;
      if (result.size() < candidate_limit) {
        result.push_back(item);
      } else {
        size_t worst = 0;
        for (size_t i = 1; i < result.size(); ++i) {
          const Candidate& a = result[i];
          const Candidate& b = result[worst];
          if (a.distance > b.distance ||
              (a.distance == b.distance &&
               (words[a.word_id].frequency < words[b.word_id].frequency ||
                (words[a.word_id].frequency == words[b.word_id].frequency &&
                 words[a.word_id].text > words[b.word_id].text))))
            worst = i;
        }
        const Candidate& old = result[worst];
        if (item.distance < old.distance ||
            (item.distance == old.distance &&
             (words[item.word_id].frequency > words[old.word_id].frequency ||
              (words[item.word_id].frequency == words[old.word_id].frequency &&
               words[item.word_id].text < words[old.word_id].text))))
          result[worst] = item;
      }
    }
    std::vector<CPChild> children = codepoint_children(node);
    for (size_t c = 0; c < children.size(); ++c) {
      const CPChild& child = children[c];
      std::vector<int> next_row(query.size() + 1);
      next_row[0] = row[0] + 1;
      int minimum = next_row[0];
      for (size_t j = 1; j <= query.size(); ++j) {
        const int substitution = row[j - 1] + (query[j - 1] == child.cp ? 0 : 1);
        const int insertion = next_row[j - 1] + 1;
        const int deletion = row[j] + 1;
        next_row[j] = std::min(substitution, std::min(insertion, deletion));
        minimum = std::min(minimum, next_row[j]);
      }
      if (minimum > max_distance)
        continue;
      const size_t old_size = candidate.size();
      candidate += child.bytes;
      fuzzy_dfs(child.node, query, next_row, max_distance, max_depth,
                candidate, result, visits);
      candidate.resize(old_size);
    }
  }

  std::vector<Candidate> fuzzy_candidates(const std::string& query) const {
    std::vector<CodePoint> cps;
    std::vector<Candidate> result;
    if (!decode_utf8(query, cps) || cps.empty() ||
        cps.size() > options.max_token_codepoints)
      return result;
    std::vector<uint32_t> values;
    values.reserve(cps.size());
    for (size_t i = 0; i < cps.size(); ++i) values.push_back(cps[i].value);
    std::vector<int> row(values.size() + 1);
    for (size_t i = 0; i < row.size(); ++i) row[i] = static_cast<int>(i);
    std::string candidate;
    size_t visits = 0;
    fuzzy_dfs(0, values, row, options.max_edit_distance,
              options.max_token_codepoints, candidate, result, visits);
    std::sort(result.begin(), result.end(), [this](const Candidate& a,
                                                   const Candidate& b) {
      if (a.distance != b.distance) return a.distance < b.distance;
      const uint64_t fa = words[a.word_id].frequency;
      const uint64_t fb = words[b.word_id].frequency;
      if (fa != fb) return fa > fb;
      return words[a.word_id].text < words[b.word_id].text;
    });
    return result;
  }

  void confusion_dfs(const std::vector<uint32_t>& source,
                     std::vector<uint32_t>& current, size_t position,
                     size_t edits_left, double cost, size_t& visits,
                     std::unordered_map<uint32_t, double>& found) const {
    if (++visits > 2048) return;
    if (position == source.size()) {
      if (edits_left < options.max_confusion_edits) {
        std::string word;
        for (size_t i = 0; i < current.size(); ++i) append_utf8(current[i], word);
        uint32_t id = 0;
        if (lookup(word, id) && word != encode(source)) {
          std::unordered_map<uint32_t, double>::iterator it = found.find(id);
          if (it == found.end() || cost < it->second) found[id] = cost;
        }
      }
      return;
    }
    current[position] = source[position];
    confusion_dfs(source, current, position + 1, edits_left, cost, visits, found);
    if (edits_left == 0) return;
    std::unordered_map<uint32_t, std::vector<Confusion> >::const_iterator it =
        confusions.find(source[position]);
    if (it == confusions.end()) return;
    for (size_t i = 0; i < it->second.size(); ++i) {
      current[position] = it->second[i].replacement;
      confusion_dfs(source, current, position + 1, edits_left - 1,
                    cost + it->second[i].cost, visits, found);
    }
  }

  std::string encode(const std::vector<uint32_t>& cps) const {
    std::string result;
    for (size_t i = 0; i < cps.size(); ++i) append_utf8(cps[i], result);
    return result;
  }

  std::vector<Candidate> all_candidates(const std::string& query) const {
    std::vector<Candidate> result = fuzzy_candidates(query);
    std::unordered_map<uint32_t, double> confusion_found;
    std::vector<CodePoint> cps;
    if (options.max_confusion_edits && decode_utf8(query, cps) &&
        cps.size() <= options.max_token_codepoints && !confusions.empty()) {
      std::vector<uint32_t> source, current(cps.size());
      for (size_t i = 0; i < cps.size(); ++i) source.push_back(cps[i].value);
      size_t visits = 0;
      confusion_dfs(source, current, 0, options.max_confusion_edits, 0.0,
                    visits, confusion_found);
    }
    for (std::unordered_map<uint32_t, double>::const_iterator it =
             confusion_found.begin(); it != confusion_found.end(); ++it) {
      bool exists = false;
      for (size_t i = 0; i < result.size(); ++i)
        if (result[i].word_id == it->first) { exists = true; break; }
      if (!exists) {
        Candidate item;
        item.word_id = it->first;
        item.distance = -1;  // Candidate came from confusion data, not edit search.
        item.extra_cost = it->second;
        result.push_back(item);
      }
    }
    return result;
  }

  std::vector<std::vector<Token> > segment(
      const std::string& text, const std::vector<CodePoint>& cps,
      size_t cp_begin, size_t cp_end) const {
    const size_t n = cp_end - cp_begin;
    struct Edge { size_t end; int id; };
    struct PathNode {
      Token token;
      std::shared_ptr<PathNode> previous;
      PathNode(const Token& t, const std::shared_ptr<PathNode>& p)
          : token(t), previous(p) {}
    };
    struct State {
      int last_id;
      double score;
      std::shared_ptr<PathNode> path;
    };
    const size_t beam_width = 32;
    const size_t output_paths = 8;
    std::vector<std::vector<Edge> > edges(n);
    for (size_t i = 0; i < n; ++i) {
      size_t node = 0;
      for (size_t j = i; j < n && j - i < options.max_token_codepoints; ++j) {
        for (size_t b = cps[cp_begin + j].begin;
             b < cps[cp_begin + j].end; ++b) {
          std::map<unsigned char, size_t>::const_iterator child =
              trie[node].children.find(static_cast<unsigned char>(text[b]));
          if (child == trie[node].children.end()) {
            node = trie.size();
            break;
          }
          node = child->second;
        }
        if (node >= trie.size()) break;
        if (trie[node].word_id) {
          Edge edge;
          edge.end = j + 1;
          edge.id = static_cast<int>(trie[node].word_id);
          edges[i].push_back(edge);
        }
      }
      Edge unknown;
      unknown.end = i + 1;
      unknown.id = -1;
      edges[i].push_back(unknown);
    }

    std::vector<std::vector<State> > states(n + 1);
    State initial;
    initial.last_id = -1;
    initial.score = 0.0;
    states[0].push_back(initial);
    for (size_t i = 0; i < n; ++i) {
      for (size_t s = 0; s < states[i].size(); ++s) {
        const State current = states[i][s];
        for (size_t e = 0; e < edges[i].size(); ++e) {
          const Edge& edge = edges[i][e];
          Token token;
          token.begin = cps[cp_begin + i].begin;
          token.end = cps[cp_begin + edge.end - 1].end;
          token.word_id = edge.id;
          token.text = text.substr(token.begin, token.end - token.begin);
          const double word_score = edge.id < 0 ? -12.0 : unigram_log(edge.id);
          double score = current.score +
                         (current.path ? transition_log(current.last_id, edge.id)
                                       : word_score);
          std::vector<State>& destination = states[edge.end];
          size_t replace_index = destination.size();
          bool same_last_id = false;
          for (size_t d = 0; d < destination.size(); ++d) {
            if (destination[d].last_id == edge.id) {
              same_last_id = true;
              if (score > destination[d].score)
                replace_index = d;
              break;
            }
          }
          if ((!same_last_id && destination.size() < beam_width) ||
              (!same_last_id &&
               (score > destination.back().score ||
                (score == destination.back().score &&
                 edge.id < destination.back().last_id))))
            replace_index = destination.size() < beam_width
                                ? destination.size() : destination.size() - 1;
          if (replace_index < destination.size() ||
              (!same_last_id && destination.size() < beam_width)) {
            State next;
            next.last_id = edge.id;
            next.score = score;
            next.path.reset(new PathNode(token, current.path));
            if (replace_index == destination.size())
              destination.push_back(next);
            else
              destination[replace_index] = next;
            std::sort(destination.begin(), destination.end(),
                      [](const State& a, const State& b) {
              if (a.score != b.score) return a.score > b.score;
              return a.last_id < b.last_id;
            });
          }
        }
      }
    }

    std::vector<std::vector<Token> > result;
    const std::vector<State>& final_states = states[n];
    for (size_t s = 0; s < final_states.size() && s < output_paths; ++s) {
      std::vector<Token> path;
      std::shared_ptr<PathNode> node = final_states[s].path;
      while (node) {
        path.push_back(node->token);
        node = node->previous;
      }
      std::reverse(path.begin(), path.end());
      result.push_back(path);
    }
    return result;
  }

  void inspect_run(const std::string& text, const std::vector<CodePoint>& cps,
                   size_t cp_begin, size_t cp_end,
                   std::vector<ChineseSpellCheckerIssue>& issues) const {
    std::vector<std::vector<Token> > paths = segment(text, cps, cp_begin, cp_end);
    std::vector<ChineseSpellCheckerIssue> run_issues;
    std::set<std::pair<size_t, size_t> > visited_spans;
    size_t windows = 0;
    for (size_t path_index = 0; path_index < paths.size(); ++path_index) {
      const std::vector<Token>& tokens = paths[path_index];
      for (size_t start = 0; start < tokens.size(); ++start) {
        std::string query;
        std::vector<int> baseline_ids;
        for (size_t count = 1; count <= options.max_span_tokens &&
                               start + count <= tokens.size(); ++count) {
          const Token& token = tokens[start + count - 1];
          std::vector<CodePoint> token_cps;
          if (!decode_utf8(token.text, token_cps) ||
              token_cps.size() > options.max_token_codepoints)
            break;
          query += token.text;
          baseline_ids.push_back(token.word_id);
          std::vector<CodePoint> query_cps;
          if (!decode_utf8(query, query_cps) ||
              query_cps.size() > options.max_token_codepoints)
            break;
          if (query_cps.size() < 2)
            continue;

          const size_t span_begin = tokens[start].begin;
          const size_t span_end = tokens[start + count - 1].end;
          if (!visited_spans.insert(std::make_pair(span_begin, span_end)).second)
            continue;
          if (++windows > options.max_candidate_windows)
            break;
          int best_previous = -1;
          int best_next = -1;
          double baseline_score = -std::numeric_limits<double>::infinity();
          for (size_t p = 0; p < paths.size(); ++p) {
            const std::vector<Token>& alternative = paths[p];
            size_t first = 0;
            while (first < alternative.size() &&
                   alternative[first].begin < span_begin) ++first;
            if (first == alternative.size() ||
                alternative[first].begin != span_begin)
              continue;
            size_t last = first;
            std::vector<int> alternative_ids;
            while (last < alternative.size() &&
                   alternative[last].end <= span_end) {
              alternative_ids.push_back(alternative[last].word_id);
              if (alternative[last].end == span_end) break;
              ++last;
            }
            if (last >= alternative.size() || alternative[last].end != span_end)
              continue;
            const int previous = first == 0 ? 0 : alternative[first - 1].word_id;
            const int next = last + 1 == alternative.size()
                                 ? 0 : alternative[last + 1].word_id;
            const double alternative_score =
                sequence_score(alternative_ids, previous, next);
            if (alternative_score > baseline_score) {
              baseline_score = alternative_score;
              best_previous = previous;
              best_next = next;
            }
          }
          if (!std::isfinite(baseline_score)) {
            best_previous = start == 0 ? 0 : tokens[start - 1].word_id;
            best_next = start + count == tokens.size()
                            ? 0 : tokens[start + count].word_id;
            baseline_score = sequence_score(baseline_ids, best_previous, best_next);
          }

          std::vector<Candidate> candidates = all_candidates(query);
          std::vector<ChineseSpellCheckerSuggestion> ranked;
          double best_gain = -std::numeric_limits<double>::infinity();
          for (size_t c = 0; c < candidates.size(); ++c) {
            const Candidate& candidate = candidates[c];
            const std::string& replacement_word = words[candidate.word_id].text;
            std::vector<CodePoint> replacement_codepoints;
            if (replacement_word == query ||
                !decode_utf8(replacement_word, replacement_codepoints) ||
                replacement_codepoints.size() < 2)
              continue;

            // Do not propose a replacement that merely drops one or more
            // complete tokens from the original span (e.g. 吃苹果 -> 苹果).
            bool deletes_whole_tokens = false;
            for (size_t p = 0; p < paths.size() && !deletes_whole_tokens; ++p) {
              const std::vector<Token>& alternative = paths[p];
              size_t first = 0;
              while (first < alternative.size() &&
                     alternative[first].begin < span_begin) ++first;
              if (first == alternative.size() ||
                  alternative[first].begin != span_begin) continue;
              size_t last = first;
              while (last < alternative.size() && alternative[last].end <= span_end &&
                     alternative[last].end != span_end) ++last;
              if (last >= alternative.size() || alternative[last].end != span_end)
                continue;
              for (size_t a = first; a <= last && !deletes_whole_tokens; ++a) {
                std::string subset;
                for (size_t b = a; b <= last; ++b) {
                  subset += alternative[b].text;
                  if ((a != first || b != last) && subset == replacement_word) {
                    for (size_t dropped = first; dropped < a; ++dropped) {
                      if (unigram_probability(alternative[dropped].word_id) >=
                          options.whole_token_drop_probability_threshold)
                        deletes_whole_tokens = true;
                    }
                    for (size_t dropped = b + 1; dropped <= last; ++dropped) {
                      if (unigram_probability(alternative[dropped].word_id) >=
                          options.whole_token_drop_probability_threshold)
                        deletes_whole_tokens = true;
                    }
                    if (deletes_whole_tokens) break;
                  }
                }
              }
            }
            if (deletes_whole_tokens)
              continue;

            std::vector<int> replacement(1, static_cast<int>(candidate.word_id));
            const double candidate_score =
                sequence_score(replacement, best_previous, best_next);
            const double edit_cost = candidate.distance < 0
                                         ? 0.0
                                         : options.edit_penalty * candidate.distance;
            const double gain = candidate_score - baseline_score - edit_cost -
                                candidate.extra_cost;
            if (gain > best_gain) best_gain = gain;
            ChineseSpellCheckerSuggestion suggestion;
            suggestion.word = replacement_word;
            suggestion.score = gain;
            suggestion.edit_distance = candidate.distance;
            ranked.push_back(suggestion);
          }
          if (ranked.empty() || best_gain < options.minimum_score_gain)
            continue;
          std::sort(ranked.begin(), ranked.end(),
                    [](const ChineseSpellCheckerSuggestion& a,
                       const ChineseSpellCheckerSuggestion& b) {
            if (a.score != b.score) return a.score > b.score;
            return a.word < b.word;
          });
          if (ranked.size() > options.max_candidates)
            ranked.resize(options.max_candidates);
          ChineseSpellCheckerIssue issue;
          issue.begin = tokens[start].begin;
          issue.end = tokens[start + count - 1].end;
          issue.original = text.substr(issue.begin, issue.end - issue.begin);
          issue.suggestions.swap(ranked);
          issue.score_gain = best_gain;
          run_issues.push_back(issue);
        }
        if (windows > options.max_candidate_windows)
          break;
      }
      if (windows > options.max_candidate_windows)
        break;
    }

    // Overlapping alternatives are resolved deterministically by highest gain.
    std::sort(run_issues.begin(), run_issues.end(),
              [](const ChineseSpellCheckerIssue& a,
                 const ChineseSpellCheckerIssue& b) {
      if (a.score_gain != b.score_gain) return a.score_gain > b.score_gain;
      if (a.begin != b.begin) return a.begin < b.begin;
      return a.end > b.end;
    });
    std::vector<ChineseSpellCheckerIssue> selected;
    for (size_t i = 0; i < run_issues.size(); ++i) {
      bool overlap = false;
      for (size_t j = 0; j < selected.size(); ++j) {
        if (run_issues[i].begin < selected[j].end &&
            selected[j].begin < run_issues[i].end) {
          overlap = true;
          break;
        }
      }
      if (!overlap) selected.push_back(run_issues[i]);
    }
    issues.insert(issues.end(), selected.begin(), selected.end());
  }
};

ChineseSpellChecker::ChineseSpellChecker(const ChineseSpellCheckerOptions& options)
    : m_impl(new Impl(options)) {}

ChineseSpellChecker::~ChineseSpellChecker() {}

bool ChineseSpellChecker::load_lexicon(const std::string& path, std::string* error) {
  return m_impl->load_lexicon(path, error);
}

bool ChineseSpellChecker::load_confusions(const std::string& path, std::string* error) {
  return m_impl->load_confusions(path, error);
}

bool ChineseSpellChecker::load_bigrams(const std::string& path, std::string* error) {
  return m_impl->load_bigrams(path, error);
}

bool ChineseSpellChecker::check(const std::string& text,
                                std::vector<ChineseSpellCheckerIssue>& issues,
                                std::string* error) const {
  issues.clear();
  if (error) error->clear();
  if (!has_lexicon()) {
    if (error) *error = "Chinese lexicon has not been loaded";
    return false;
  }
  if (text.size() > m_impl->options.max_input_bytes) {
    if (error) *error = "input exceeds configured byte limit";
    return false;
  }
  std::vector<CodePoint> cps;
  if (!decode_utf8(text, cps)) {
    if (error) *error = "input is not valid UTF-8";
    return false;
  }
  for (size_t i = 0; i < cps.size();) {
    if (!is_han(cps[i].value)) {
      ++i;
      continue;
    }
    const size_t begin = i;
    while (i < cps.size() && is_han(cps[i].value)) ++i;
    if (i - begin > m_impl->options.max_han_run_codepoints) {
      if (error) *error = "Chinese text run exceeds configured code-point limit";
      issues.clear();
      return false;
    }
    m_impl->inspect_run(text, cps, begin, i, issues);
  }
  std::sort(issues.begin(), issues.end(),
            [](const ChineseSpellCheckerIssue& a,
               const ChineseSpellCheckerIssue& b) {
    return a.begin < b.begin;
  });
  return true;
}

bool ChineseSpellChecker::has_lexicon() const {
  return m_impl->words.size() > 1;
}

bool ChineseSpellChecker::has_confusions() const {
  return !m_impl->confusions.empty();
}

bool ChineseSpellChecker::has_bigrams() const {
  return m_impl->has_bigram_model;
}
