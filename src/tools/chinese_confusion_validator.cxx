/* Validate a UTF-8 Chinese character-confusion TSV file. */
#include "chinese_spellchecker.hxx"

#include <iostream>
#include <string>

int main(int argc, char** argv) {
  if (argc != 2) {
    std::cerr << "Usage: " << argv[0] << " CONFUSIONS.tsv\n";
    return 2;
  }
  ChineseSpellChecker checker;
  std::string error;
  if (!checker.load_confusions(argv[1], &error)) {
    std::cerr << error << '\n';
    return 1;
  }
  std::cout << "Confusion table is valid UTF-8 TSV";
  if (!checker.has_confusions())
    std::cout << " (empty)";
  std::cout << '\n';
  return 0;
}
