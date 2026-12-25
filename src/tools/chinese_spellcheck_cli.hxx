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

#ifndef HUNSPELL_CHINESE_SPELLCHECK_CLI_HXX_
#define HUNSPELL_CHINESE_SPELLCHECK_CLI_HXX_

#include "chinese_spellchecker.hxx"

#include <iosfwd>
#include <string>

// The CLI supports the standard Hunspell -l and -L output styles in addition
// to a diagnostic report that includes byte offsets and suggestions.
enum ChineseSpellcheckOutputMode {
  CHINESE_SPELLCHECK_REPORT,
  CHINESE_SPELLCHECK_WORDS,
  CHINESE_SPELLCHECK_LINES
};

bool is_chinese_spellcheck_dictionary(const char* name);
bool contains_chinese_spellcheck_dictionary(const char* dictionary_list);

int chinese_spellcheck_stream(ChineseSpellChecker& checker,
                              std::istream& input,
                              std::ostream& output,
                              std::ostream& errors,
                              const std::string& filename,
                              ChineseSpellcheckOutputMode mode);

int chinese_spellcheck_files(ChineseSpellChecker& checker,
                             int argc,
                             char** argv,
                             int first_file,
                             ChineseSpellcheckOutputMode mode);

#endif  // HUNSPELL_CHINESE_SPELLCHECK_CLI_HXX_
