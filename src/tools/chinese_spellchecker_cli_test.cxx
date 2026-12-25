#include "chinese_spellcheck_cli.hxx"

#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

namespace {

bool require(bool condition, const char* message) {
  if (!condition)
    std::cerr << "FAIL: " << message << '\n';
  return condition;
}

}  // namespace

int main(int argc, char** argv) {
  const char* lexicon_path = argc > 1 ? argv[1] : "testdata/chinese-synthetic.lexicon";
  const char* confusion_path = argc > 2 ? argv[2] : "testdata/chinese-synthetic.confusions";
  const char* bigram_path = argc > 3 ? argv[3] : "testdata/chinese-synthetic.bigrams";
  bool ok = true;
  ok &= require(is_chinese_spellcheck_dictionary("zh_CN"),
                "recognizes simplified Chinese dictionary name");
  ok &= require(is_chinese_spellcheck_dictionary("zh_TW"),
                "recognizes traditional Chinese dictionary name");
  ok &= require(!is_chinese_spellcheck_dictionary("en_US"),
                "leaves ordinary dictionaries unchanged");
  ok &= require(contains_chinese_spellcheck_dictionary("en_US,zh_CN"),
                "detects Chinese in a multi-dictionary list");
  ok &= require(!contains_chinese_spellcheck_dictionary("en_US,de_DE"),
                "does not misidentify non-Chinese dictionaries");

  ChineseSpellChecker checker;
  std::string error;
  ok &= require(checker.load_lexicon(lexicon_path, &error),
                "loads synthetic test lexicon");
  ok &= require(checker.load_confusions(confusion_path, &error),
                "loads synthetic confusion table");
  ok &= require(checker.load_bigrams(bigram_path, &error),
                "loads synthetic bigram model");

  std::istringstream input("我喜欢吃苹菓\r\n我喜欢吃苹果\n");
  std::ostringstream output;
  std::ostringstream errors;
  int status = chinese_spellcheck_stream(checker, input, output, errors,
                                         std::string(), CHINESE_SPELLCHECK_REPORT);
  ok &= require(status == 0, "processes UTF-8 standard input");
  ok &= require(output.str().find("苹菓 -> 苹果") != std::string::npos,
                "reports typo and suggestion");
  ok &= require(output.str().find("我喜欢吃苹果") == std::string::npos,
                "does not report clean line");
  ok &= require(errors.str().empty(), "does not emit error for valid input");

  std::string oversized_line(16u * 1024u * 1024u + 1u, 'x');
  std::istringstream oversized_input(oversized_line);
  output.str(std::string());
  output.clear();
  errors.str(std::string());
  errors.clear();
  status = chinese_spellcheck_stream(checker, oversized_input, output, errors,
                                     std::string(), CHINESE_SPELLCHECK_REPORT);
  ok &= require(status != 0 &&
                    errors.str().find("input line exceeds 16 MiB limit") !=
                        std::string::npos,
                "bounds CLI line buffering before passing data to the checker");

  std::istringstream words_input("我喜欢吃苹菓\n");
  output.str(std::string());
  output.clear();
  status = chinese_spellcheck_stream(checker, words_input, output, errors,
                                     std::string(), CHINESE_SPELLCHECK_WORDS);
  ok &= require(status == 0 && output.str() == "苹菓\n",
                "supports Hunspell -l style word output");

  std::istringstream lines_input("我喜欢吃苹菓\n");
  output.str(std::string());
  output.clear();
  status = chinese_spellcheck_stream(checker, lines_input, output, errors,
                                     std::string(), CHINESE_SPELLCHECK_LINES);
  ok &= require(status == 0 && output.str() == "我喜欢吃苹菓\n",
                "supports Hunspell -L style line output");

  const char* filename = "chinese-spellchecker-cli-test-input.txt";
  {
    std::ofstream file(filename, std::ios::binary);
    file << "我喜欢吃苹菓\n";
  }
  char program_name[] = "hunspell";
  char input_name[] = "chinese-spellchecker-cli-test-input.txt";
  char* file_argv[] = {program_name, input_name};
  std::ostringstream file_output;
  std::streambuf* original_output = std::cout.rdbuf(file_output.rdbuf());
  status = chinese_spellcheck_files(checker, 2, file_argv, 1,
                                   CHINESE_SPELLCHECK_REPORT);
  std::cout.rdbuf(original_output);
  ok &= require(status == 0 &&
                    file_output.str().find("chinese-spellchecker-cli-test-input.txt:1:") !=
                        std::string::npos &&
                    file_output.str().find("苹菓 -> 苹果") != std::string::npos,
                "processes files and labels diagnostics with the filename");
  std::remove(filename);

  if (!ok)
    return 1;
  std::cout << "Chinese CLI integration tests passed\n";
  return 0;
}
