# Needs CompCert, from nanoFahr's opam switch: eval "$(opam env --switch=nanofahr-vst)"
#
# The compiler is built with CompCert. clang appears once, for a sanitizer build of the tests, because
# CompCert has no sanitizers. It never ships.

CCOMP  ?= ccomp
CLANG  ?= clang
PYTHON ?= python3
BUILD   = build
SRC     = src/main.c src/lex.c src/parse.c src/check.c src/gen.c
HDR     = src/lex.h src/ast.h host/mfrun.h

# mfc carries nanoFahr's assembler and its runner inside itself. Tested against nanoFahr v0.1.0.
NANOFAHR ?= ../nanoFahr
NF_SRC   = $(NANOFAHR)/src
NF_VM    = $(NF_SRC)/nf_vm.c $(NF_SRC)/nf_sqrt.c $(NF_SRC)/nf_check.c $(NF_SRC)/nf_file.c

# Linked statically, so a built program needs nothing installed.
RAYLIB      ?= /opt/homebrew
RAYLIB_LIBS ?= -framework Cocoa -framework IOKit -framework OpenGL -framework CoreVideo -framework CoreAudio -framework AudioToolbox

.PHONY: all test clean install

# First, so that a bare make builds and never installs.
all: $(BUILD)/mfc

# PREFIX=/opt/homebrew needs no sudo on a Mac with Homebrew.
PREFIX ?= /usr/local

install: $(BUILD)/mfc
	mkdir -p $(DESTDIR)$(PREFIX)/bin $(DESTDIR)$(PREFIX)/share/man/man1
	cp $(BUILD)/mfc $(DESTDIR)$(PREFIX)/bin/mfc
	cp man/mfc.1 $(DESTDIR)$(PREFIX)/share/man/man1/mfc.1

$(BUILD)/mfrun: host/mfrun.c host/mfrun.h $(NF_VM)
	mkdir -p $(BUILD)
	$(CCOMP) -O -I$(NF_SRC) -Ihost -o $@ host/mfrun.c $(NF_VM)

# The machine is still built with CompCert. Only the window's host code needs clang, as raylib cannot go through CompCert.
$(BUILD)/mfrun_window: host/mfrun.c host/mfrun.h host/mfwindow.c host/mfwindow.h $(NF_VM)
	mkdir -p $(BUILD)/nf
	cd $(BUILD)/nf && $(CCOMP) -O -I$(abspath $(NF_SRC)) -c $(abspath $(NF_VM))
	$(CLANG) -std=c11 -O1 -Wall -Wextra -DMF_WINDOW -I$(NF_SRC) -Ihost -I$(RAYLIB)/include -o $@ host/mfrun.c host/mfwindow.c $(BUILD)/nf/*.o $(RAYLIB)/lib/libraylib.a $(RAYLIB_LIBS)

$(BUILD)/runner_data.o: $(BUILD)/mfrun $(BUILD)/mfrun_window tools/embed.py
	$(PYTHON) tools/embed.py $(BUILD)/mfrun mf_runner $(BUILD)/runner_data.c
	$(PYTHON) tools/embed.py $(BUILD)/mfrun_window mf_window_runner $(BUILD)/window_data.c
	cat $(BUILD)/window_data.c >> $(BUILD)/runner_data.c
	$(CCOMP) -c -o $@ $(BUILD)/runner_data.c

$(BUILD)/nfas_lib.c: $(NANOFAHR)/tools/nfas.c
	mkdir -p $(BUILD)
	printf '#define main nfas_main\n#include "$(abspath $(NANOFAHR))/tools/nfas.c"\n' > $@

$(BUILD)/mfc: $(SRC) $(HDR) $(BUILD)/runner_data.o $(BUILD)/nfas_lib.c
	$(CCOMP) -O -Isrc -Ihost -I$(NF_SRC) -o $@ $(SRC) $(BUILD)/runner_data.o $(BUILD)/nfas_lib.c $(NF_SRC)/nf_file.c

$(BUILD)/mfc_asan: $(SRC) $(HDR) $(BUILD)/runner_data.o $(BUILD)/nfas_lib.c
	$(CLANG) -std=c11 -Wall -Wextra -g -fsanitize=address,undefined -fno-sanitize-recover=all -Isrc -Ihost -I$(NF_SRC) -o $@ $(SRC) $(BUILD)/runner_data.o $(BUILD)/nfas_lib.c $(NF_SRC)/nf_file.c

test: $(BUILD)/mfc $(BUILD)/mfc_asan
	$(PYTHON) tests/check_docs.py $(SRC) host/mfrun.c host/mfwindow.c
	$(PYTHON) tests/parse.py $(BUILD)/mfc $(BUILD)/mfc_asan
	$(PYTHON) tests/check.py $(BUILD)/mfc $(BUILD)/mfc_asan
	$(PYTHON) tests/check_reference.py $(BUILD)/mfc
	$(PYTHON) tools/gen_internals.py --check
	$(PYTHON) tests/gen.py $(BUILD)/mfc $(BUILD)/mfc_asan

clean:
	rm -rf $(BUILD)
