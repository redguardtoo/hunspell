bin_PROGRAMS=analyze chmorph hunspell munch unmunch hzip hunzip

AM_CPPFLAGS=-I${top_builddir}/src/hunspell -I${top_srcdir}/src/hunspell -I${top_srcdir}/src/parsers  -DHUNSPELL_DATADIR=\"$(datadir)\" $(HUNSPELL_STATIC_DEFINE)

hzip_SOURCES=hzip.cxx
hunzip_SOURCES=hunzip.cxx
hunzip_LDADD = ../hunspell/libhunspell-1.7.la

munch_SOURCES=munch.cxx munch.h
unmunch_SOURCES=unmunch.cxx unmunch.h

example_SOURCES=example.cxx
example_LDADD = ../hunspell/libhunspell-1.7.la

hunspell_SOURCES=hunspell.cxx chinese_spellcheck_cli.cxx \
                 chinese_spellcheck_cli.hxx
nodist_hunspell_SOURCES= ../../config.h
hunspell_LDADD = @LIBINTL@ @LIBICONV@ ../parsers/libparsers.a \
	../hunspell/libhunspell-1.7.la @CURSESLIB@ @READLINELIB@

analyze_SOURCES=analyze.cxx
analyze_LDADD = ../hunspell/libhunspell-1.7.la

chmorph_SOURCES=chmorph.cxx
chmorph_LDADD = ../parsers/libparsers.a ../hunspell/libhunspell-1.7.la

noinst_PROGRAMS=example persdiccrash chinese_model_builder \
                chinese_spellchecker_test chinese_spellchecker_benchmark \
                chinese_spellchecker_eval chinese_confusion_validator \
                chinese_spellchecker_cli_test

EXTRA_DIST = testdata/chinese-synthetic.lexicon \
             testdata/chinese-synthetic.confusions \
             testdata/chinese-synthetic.bigrams \
             testdata/chinese-synthetic-eval.tsv

# Offline Chinese model utilities and focused tests.
chinese_model_builder_SOURCES=chinese_model_builder.cxx

chinese_spellchecker_test_SOURCES=chinese_spellchecker_test.cxx
chinese_spellchecker_test_LDADD = ../hunspell/libhunspell-1.7.la

chinese_spellchecker_benchmark_SOURCES=chinese_spellchecker_benchmark.cxx
chinese_spellchecker_benchmark_LDADD = ../hunspell/libhunspell-1.7.la

chinese_spellchecker_cli_test_SOURCES=chinese_spellchecker_cli_test.cxx \
                                      chinese_spellcheck_cli.cxx \
                                      chinese_spellcheck_cli.hxx
chinese_spellchecker_cli_test_LDADD = ../hunspell/libhunspell-1.7.la

check-local: chinese_spellchecker_test chinese_spellchecker_cli_test hunspell
	./chinese_spellchecker_test
	./chinese_spellchecker_cli_test \
	  "$(abs_srcdir)/testdata/chinese-synthetic.lexicon" \
	  "$(abs_srcdir)/testdata/chinese-synthetic.confusions" \
	  "$(abs_srcdir)/testdata/chinese-synthetic.bigrams"
	@output=`printf '我喜欢吃苹菓\n' | \
	  HUNSPELL_CHINESE_LEXICON="$(abs_srcdir)/testdata/chinese-synthetic.lexicon" \
	  HUNSPELL_CHINESE_CONFUSIONS="$(abs_srcdir)/testdata/chinese-synthetic.confusions" \
	  HUNSPELL_CHINESE_BIGRAMS="$(abs_srcdir)/testdata/chinese-synthetic.bigrams" \
	  ./hunspell -d zh_CN -l`; \
	  test "$$output" = '苹菓' || { echo "Chinese hunspell -d zh_CN -l integration test failed: $$output"; exit 1; }
	@printf '我喜欢吃苹菓\n' | \
	  HUNSPELL_CHINESE_LEXICON="$(abs_srcdir)/testdata/chinese-synthetic.lexicon" \
	  HUNSPELL_CHINESE_CONFUSIONS="$(abs_srcdir)/testdata/chinese-synthetic.confusions" \
	  HUNSPELL_CHINESE_BIGRAMS="$(abs_srcdir)/testdata/chinese-synthetic.bigrams" \
	  ./hunspell -d zh_CN | grep -F '苹菓 -> 苹果' >/dev/null
	@output=`printf '我喜欢吃苹菓\n' | \
	  HUNSPELL_CHINESE_LEXICON="$(abs_srcdir)/testdata/chinese-synthetic.lexicon" \
	  HUNSPELL_CHINESE_CONFUSIONS="$(abs_srcdir)/testdata/chinese-synthetic.confusions" \
	  HUNSPELL_CHINESE_BIGRAMS="$(abs_srcdir)/testdata/chinese-synthetic.bigrams" \
	  ./hunspell -d zh_CN -L`; \
	  test "$$output" = '我喜欢吃苹菓' || { echo "Chinese hunspell -L integration test failed: $$output"; exit 1; }
	@output=`printf '苹菓\n' | \
	  HUNSPELL_CHINESE_LEXICON="$(abs_srcdir)/testdata/chinese-synthetic.lexicon" \
	  HUNSPELL_CHINESE_CONFUSIONS="$(abs_srcdir)/testdata/chinese-synthetic.confusions" \
	  HUNSPELL_CHINESE_BIGRAMS="$(abs_srcdir)/testdata/chinese-synthetic.bigrams" \
	  ./hunspell -d zh_CN -w`; \
	  test "$$output" = '苹菓' || { echo "Chinese hunspell -w integration test failed: $$output"; exit 1; }
	@tmpfile=chinese-spellcheck-cli-test-$$$$.txt; \
	  trap 'rm -f "$$tmpfile"' 0; \
	  printf '我喜欢吃苹菓\n' > "$$tmpfile"; \
	  HUNSPELL_CHINESE_LEXICON="$(abs_srcdir)/testdata/chinese-synthetic.lexicon" \
	  HUNSPELL_CHINESE_CONFUSIONS="$(abs_srcdir)/testdata/chinese-synthetic.confusions" \
	  HUNSPELL_CHINESE_BIGRAMS="$(abs_srcdir)/testdata/chinese-synthetic.bigrams" \
	  ./hunspell -d zh_CN "$$tmpfile" | grep -F '苹菓 -> 苹果' >/dev/null

chinese_spellchecker_eval_SOURCES=chinese_spellchecker_eval.cxx
chinese_spellchecker_eval_LDADD = ../hunspell/libhunspell-1.7.la

chinese_confusion_validator_SOURCES=chinese_confusion_validator.cxx
chinese_confusion_validator_LDADD = ../hunspell/libhunspell-1.7.la

persdiccrash_SOURCES=persdiccrash.cxx
persdiccrash_LDADD = ../hunspell/libhunspell-1.7.la

dist_bin_SCRIPTS=makealias affixcompress wordforms ispellaff2myspell wordlist2hunspell
