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
 * ***** END LICENSE BLOCK ***** */

#include "chinese_spellcheck_cli.hxx"

#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {

bool is_chinese_language_tag(const std::string& name) {
  return name == "zh_CN" || name == "zh_TW";
}

}  // namespace

bool is_chinese_spellcheck_dictionary(const char* name) {
  return name && is_chinese_language_tag(name);
}

bool contains_chinese_spellcheck_dictionary(const char* dictionary_list) {
  if (!dictionary_list)
    return false;
  const std::string list(dictionary_list);
  std::string::size_type begin = 0;
  while (begin <= list.size()) {
    const std::string::size_type end = list.find(',', begin);
    const std::string item = list.substr(begin, end - begin);
    if (is_chinese_language_tag(item))
      return true;
    if (end == std::string::npos)
      break;
    begin = end + 1;
  }
  return false;
}

namespace {

const size_t kMaxChineseCliLineBytes = 16u * 1024u * 1024u;

int process_chinese_line(ChineseSpellChecker& checker,
                         std::string& line,
                         size_t line_number,
                         std::ostream& output,
                         std::ostream& errors,
                         const std::string& filename,
                         ChineseSpellcheckOutputMode mode) {
  // std::getline removes '\n' but leaves the '\r' from CRLF input. It is a
  // line terminator, not part of the text passed to the UTF-8 checker.
  if (!line.empty() && line[line.size() - 1] == '\r')
    line.erase(line.size() - 1);

  std::vector<ChineseSpellCheckerIssue> issues;
  std::string error;
  if (!checker.check(line, issues, &error)) {
    if (!filename.empty())
      errors << filename << ':';
    errors << "line " << line_number << ": " << error << '\n';
    return 1;
  }
  if (issues.empty())
    return 0;

  if (mode == CHINESE_SPELLCHECK_LINES) {
    // Both Hunspell -L and -w are line-oriented filters. -w is intended
    // for one-word-per-line input, while -L accepts arbitrary text lines.
    output << line << '\n';
    return output.good() ? 0 : 1;
  }

  for (size_t i = 0; i < issues.size(); ++i) {
    const ChineseSpellCheckerIssue& issue = issues[i];
    if (mode == CHINESE_SPELLCHECK_WORDS) {
      output << issue.original << '\n';
      continue;
    }

    if (!filename.empty())
      output << filename << ':';
    else
      output << "line ";
    output << line_number << ": bytes [" << issue.begin << ',' << issue.end
           << "): " << issue.original << " -> ";
    if (issue.suggestions.empty()) {
      output << "(no suggestion)";
    } else {
      for (size_t j = 0; j < issue.suggestions.size(); ++j) {
        if (j)
          output << ", ";
        output << issue.suggestions[j].word;
      }
    }
    output << '\n';
  }
  return output.good() ? 0 : 1;
}

}  // namespace

int chinese_spellcheck_stream(ChineseSpellChecker& checker,
                              std::istream& input,
                              std::ostream& output,
                              std::ostream& errors,
                              const std::string& filename,
                              ChineseSpellcheckOutputMode mode) {
  char buffer[8192];
  std::string line;
  size_t line_number = 0;
  for (;;) {
    input.read(buffer, sizeof(buffer));
    const std::streamsize count = input.gcount();
    for (std::streamsize i = 0; i < count; ++i) {
      if (buffer[i] == '\n') {
        ++line_number;
        if (process_chinese_line(checker, line, line_number, output, errors,
                                 filename, mode) != 0)
          return 1;
        line.clear();
      } else {
        if (line.size() >= kMaxChineseCliLineBytes) {
          if (!filename.empty())
            errors << filename << ':';
          errors << "line " << (line_number + 1)
                 << ": input line exceeds 16 MiB limit\n";
          return 1;
        }
        line.push_back(buffer[i]);
      }
    }
    if (input.bad()) {
      if (!filename.empty())
        errors << filename << ": ";
      errors << "error reading input\n";
      return 1;
    }
    if (input.eof())
      break;
    if (input.fail()) {
      if (!filename.empty())
        errors << filename << ": ";
      errors << "error reading input\n";
      return 1;
    }
  }

  // Match std::getline semantics: process a final unterminated line, but do
  // not synthesize an extra empty line when the input ends in '\n'.
  if (!line.empty()) {
    ++line_number;
    if (process_chinese_line(checker, line, line_number, output, errors,
                             filename, mode) != 0)
      return 1;
  }
  if (!output.good()) {
    errors << "error writing output\n";
    return 1;
  }
  return 0;
}

int chinese_spellcheck_files(ChineseSpellChecker& checker,
                             int argc,
                             char** argv,
                             int first_file,
                             ChineseSpellcheckOutputMode mode) {
  if (first_file < 0)
    return chinese_spellcheck_stream(checker, std::cin, std::cout, std::cerr,
                                     std::string(), mode);

  for (int i = first_file; i < argc; ++i) {
    std::ifstream input(argv[i], std::ios::in | std::ios::binary);
    if (!input) {
      std::cerr << "Can't open " << argv[i] << ".\n";
      return 1;
    }
    const int status = chinese_spellcheck_stream(
        checker, input, std::cout, std::cerr, argv[i], mode);
    if (status != 0)
      return status;
  }
  return 0;
}
