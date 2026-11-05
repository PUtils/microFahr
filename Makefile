# Needs CompCert, from nanoFahr's opam switch: eval "$(opam env --switch=nanofahr-vst)"
#
# The compiler is built with CompCert. clang appears once, for a sanitizer build of the tests, because
# CompCert has no sanitizers. It never ships.

CCOMP  ?= ccomp
CLANG  ?= clang
PYTHON ?= python3
BUILD   = build
SRC     = src/main.c src/lex.c src/parse.c src/check.c src/gen.c
HDR     = src/lex.h src/ast.h

.PHONY: all test clean

all: $(BUILD)/mfc

$(BUILD)/mfc: $(SRC) $(HDR)
	mkdir -p $(BUILD)
	$(CCOMP) -O -Isrc -o $@ $(SRC)

$(BUILD)/mfc_asan: $(SRC) $(HDR)
	mkdir -p $(BUILD)
	$(CLANG) -std=c99 -Wall -Wextra -g -fsanitize=address,undefined -fno-sanitize-recover=all -Isrc -o $@ $(SRC)

test: $(BUILD)/mfc $(BUILD)/mfc_asan
	$(PYTHON) tests/check_docs.py $(SRC)
	$(PYTHON) tests/parse.py $(BUILD)/mfc $(BUILD)/mfc_asan
	$(PYTHON) tests/check.py $(BUILD)/mfc $(BUILD)/mfc_asan
	$(PYTHON) tests/check_reference.py $(BUILD)/mfc
	$(PYTHON) tools/gen_internals.py --check
	$(PYTHON) tests/gen.py $(BUILD)/mfc $(BUILD)/mfc_asan

clean:
	rm -rf $(BUILD)
