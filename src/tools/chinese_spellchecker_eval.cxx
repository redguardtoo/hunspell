/* Evaluate a labeled UTF-8 TSV set. Each row is:
 * text<TAB>-<TAB>-<TAB>-                         (clean sample)
 * text<TAB>byte-begin<TAB>byte-end<TAB>good1|good2 (one expected error)
 */
#include "chinese_spellchecker.hxx"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {
std::vector<std::string> split(const std::string& text, char separator) {
  std::vector<std::string> fields;
  size_t start = 0;
  for (;;) {
    size_t pos = text.find(separator, start);
    if (pos == std::string::npos) {
      fields.push_back(text.substr(start));
      return fields;
    }
    fields.push_back(text.substr(start, pos - start));
    start = pos + 1;
  }
}

bool is_utf8_boundary(const std::string& text, size_t offset) {
  return offset <= text.size() &&
         (offset == text.size() ||
          (static_cast<unsigned char>(text[offset]) & 0xc0) != 0x80);
}

bool parse_offset(const std::string& text, size_t& value) {
  if (text.empty()) return false;
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] < '0' || text[i] > '9') return false;
  }
  char* end = nullptr;
  unsigned long long parsed = std::strtoull(text.c_str(), &end, 10);
  if (!end || *end != '\0') return false;
  value = static_cast<size_t>(parsed);
  return true;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3 || argc > 5) {
    std::cerr << "Usage: " << argv[0]
              << " LEXICON.tsv LABELED.tsv [CONFUSIONS.tsv|-] [BIGRAMS.tsv|-]\n";
    return 2;
  }
  ChineseSpellChecker checker;
  std::string error;
  if (!checker.load_lexicon(argv[1], &error)) {
    std::cerr << error << '\n';
    return 1;
  }
  if (argc >= 4 && std::string(argv[3]) != "-" &&
      !checker.load_confusions(argv[3], &error)) {
    std::cerr << error << '\n';
    return 1;
  }
  if (argc >= 5 && std::string(argv[4]) != "-" &&
      !checker.load_bigrams(argv[4], &error)) {
    std::cerr << error << '\n';
    return 1;
  }
  std::ifstream input(argv[2], std::ios::binary);
  if (!input) {
    std::cerr << "Cannot open labeled set: " << argv[2] << '\n';
    return 1;
  }

  size_t samples = 0, clean_samples = 0, clean_false_positive_samples = 0;
  size_t expected_errors = 0, true_positives = 0, false_positives = 0;
  size_t false_negatives = 0, detected_errors = 0, top1_correct = 0, top3_correct = 0;
  std::string line;
  size_t line_number = 0;
  while (std::getline(input, line)) {
    ++line_number;
    if (line.empty() || line[0] == '#') continue;
    std::vector<std::string> fields = split(line, '\t');
    if (fields.size() != 4) {
      std::cerr << "Expected four TSV fields at dataset line " << line_number << '\n';
      return 1;
    }
    ++samples;
    const bool clean = fields[1] == "-" && fields[2] == "-";
    size_t expected_begin = 0, expected_end = 0;
    std::vector<std::string> acceptable;
    if (!clean) {
      if (!parse_offset(fields[1], expected_begin) ||
          !parse_offset(fields[2], expected_end) ||
          expected_end <= expected_begin || expected_end > fields[0].size() ||
          !is_utf8_boundary(fields[0], expected_begin) ||
          !is_utf8_boundary(fields[0], expected_end) ||
          fields[3].empty() || fields[3] == "-") {
        std::cerr << "Invalid expected span/correction at dataset line "
                  << line_number << '\n';
        return 1;
      }
      acceptable = split(fields[3], '|');
      ++expected_errors;
    } else {
      ++clean_samples;
      if (fields[3] != "-") {
        std::cerr << "Clean rows must use '-' in the correction field at line "
                  << line_number << '\n';
        return 1;
      }
    }

    std::vector<ChineseSpellCheckerIssue> issues;
    if (!checker.check(fields[0], issues, &error)) {
      std::cerr << "Dataset line " << line_number << ": " << error << '\n';
      return 1;
    }
    if (clean && !issues.empty()) ++clean_false_positive_samples;
    bool exact_detected = false;
    for (size_t i = 0; i < issues.size(); ++i) {
      if (!clean && issues[i].begin == expected_begin &&
          issues[i].end == expected_end && !exact_detected) {
        exact_detected = true;
        ++true_positives;
        ++detected_errors;
        bool top1 = !issues[i].suggestions.empty() &&
                    std::find(acceptable.begin(), acceptable.end(),
                              issues[i].suggestions[0].word) != acceptable.end();
        bool top3 = false;
        for (size_t j = 0; j < issues[i].suggestions.size() && j < 3; ++j) {
          if (std::find(acceptable.begin(), acceptable.end(),
                        issues[i].suggestions[j].word) != acceptable.end())
            top3 = true;
        }
        if (top1) ++top1_correct;
        if (top3) ++top3_correct;
      } else {
        ++false_positives;
      }
    }
    if (!clean && !exact_detected) ++false_negatives;
  }
  if (!input.eof()) {
    std::cerr << "Error reading labeled set.\n";
    return 1;
  }

  const double precision_denominator =
      static_cast<double>(true_positives + false_positives);
  const double recall_denominator =
      static_cast<double>(true_positives + false_negatives);
  const double clean_denominator = static_cast<double>(clean_samples);
  const double detected_denominator = static_cast<double>(detected_errors);
  std::cout << "samples=" << samples << " clean_samples=" << clean_samples
            << " expected_errors=" << expected_errors << '\n'
            << "TP=" << true_positives << " FP=" << false_positives
            << " FN=" << false_negatives << '\n'
            << "precision=" << (precision_denominator ? true_positives / precision_denominator : 0.0)
            << " recall=" << (recall_denominator ? true_positives / recall_denominator : 0.0)
            << " clean_false_positive_rate="
            << (clean_denominator ? clean_false_positive_samples / clean_denominator : 0.0)
            << '\n'
            << "top1_accuracy_on_detected="
            << (detected_denominator ? top1_correct / detected_denominator : 0.0)
            << " top3_accuracy_on_detected="
            << (detected_denominator ? top3_correct / detected_denominator : 0.0)
            << " detected_error_denominator=" << detected_errors << '\n';
  return 0;
}
