# mfc is built with CompCert, from nanoFahr's opam switch: eval "$(opam env --switch=nanofahr-vst)"
#
# The machine inside every program mfc builds is nanoFahr's runner, hol/vm/nfrun.pnk: its loader and the VM, vm.pnk and float.pnk, proved
# in HOL4. It is the Arm64 code nanoFahr compiles in the logic, hol/vm/compiled/nfrun_compiled.S, which nfrun_compiled_correct is about,
# when nanoFahr has built it. Otherwise cake, from CAKE, compiles the same Pancake, as nanoFahr's tests do. host/mfrun.c is its C side,
# in place of nanoFahr's hol/vm/rt/nfrt.c, and is built with clang, as the compiled code is assembled. clang also builds the window's
# host code, as raylib cannot go through CompCert, and a sanitizer build of the tests, as CompCert has no sanitizers. That one never ships.

CCOMP  ?= ccomp
CLANG  ?= clang
PYTHON ?= python3
BUILD   = build
SRC     = src/main.c src/lex.c src/parse.c src/check.c src/gen.c src/proofs.c
HDR     = src/lex.h src/ast.h host/mfrun.h

# mfc carries nanoFahr's assembler, tools/nfas.c, and its runner inside itself. Tested against nanoFahr's main at 36337e9.
NANOFAHR ?= ../nanoFahr
NF_TOOLS  = $(NANOFAHR)/tools
NF_VMDIR  = $(NANOFAHR)/hol/vm

# The runner's code: nanoFahr's compiled runner if it is there, else cake's compile of the same source.
NF_COMPILED = $(NF_VMDIR)/compiled/nfrun_compiled.S
ifneq ($(wildcard $(NF_COMPILED)),)
NFRUN_S   = $(NF_COMPILED)
NFRUN_DEF =
else
CAKE     ?= $(error set CAKE to the directory holding cake, or build nanoFahr's hol/vm/compiled)
NFRUN_S   = $(BUILD)/nfrun_cake.S
# cake cannot spell Pancake's TopAddr, so nfrun.pnk's TOPADDR becomes a fixed end of memory, 512 MiB as in nanoFahr's tests, and
# mfrun.c gives it at least that much. A program then has a little under 512 MiB.
NF_TOP    = 536870912
NFRUN_DEF = -DMF_TOP_BYTES=$(NF_TOP)ULL
endif

# Linked statically, so a built program needs nothing installed.
RAYLIB      ?= /opt/homebrew
RAYLIB_LIBS ?= -framework Cocoa -framework IOKit -framework OpenGL -framework CoreVideo -framework CoreAudio -framework AudioToolbox

.PHONY: all test clean install proofs

# First, so that a bare make builds and never installs.
all: $(BUILD)/mfc

# PREFIX=/opt/homebrew needs no sudo on a Mac with Homebrew.
PREFIX ?= /usr/local

install: $(BUILD)/mfc
	mkdir -p $(DESTDIR)$(PREFIX)/bin $(DESTDIR)$(PREFIX)/share/man/man1
	cp $(BUILD)/mfc $(DESTDIR)$(PREFIX)/bin/mfc
	cp man/mfc.1 $(DESTDIR)$(PREFIX)/share/man/man1/mfc.1

$(BUILD)/nfrun_cake.S: $(NF_VMDIR)/vm.pnk $(NF_VMDIR)/float.pnk $(NF_VMDIR)/nfrun.pnk
	mkdir -p $(BUILD)
	cat $^ | sed 's/TOPADDR/(@base + $(NF_TOP))/' > $(BUILD)/nfrun_all.pnk
	"$(CAKE)/cake" --pancake --target=arm8 < $(BUILD)/nfrun_all.pnk > $@

$(BUILD)/mfrun: host/mfrun.c host/mfrun.h $(NFRUN_S)
	mkdir -p $(BUILD)
	$(CLANG) -std=c11 -O2 -Wall -Wextra $(NFRUN_DEF) -Ihost -o $@ $(NFRUN_S) host/mfrun.c

$(BUILD)/mfrun_window: host/mfrun.c host/mfrun.h host/mfwindow.c host/mfwindow.h $(NFRUN_S)
	mkdir -p $(BUILD)
	$(CLANG) -std=c11 -O2 -Wall -Wextra -DMF_WINDOW $(NFRUN_DEF) -Ihost -I$(RAYLIB)/include -o $@ $(NFRUN_S) host/mfrun.c host/mfwindow.c $(RAYLIB)/lib/libraylib.a $(RAYLIB_LIBS)

# nanoFahr's own assembler and runner, which the tests compare against.
$(BUILD)/nfas: $(NF_TOOLS)/nfas.c $(NF_TOOLS)/nf_file.c $(NF_TOOLS)/nf_file.h
	mkdir -p $(BUILD)
	$(CLANG) -std=c11 -O2 -I$(NF_TOOLS) -o $@ $(NF_TOOLS)/nfas.c $(NF_TOOLS)/nf_file.c

$(BUILD)/nfrun: $(NFRUN_S) $(NF_VMDIR)/rt/nfrt.c
	mkdir -p $(BUILD)
	$(CLANG) -std=c11 -O2 -o $@ $(NFRUN_S) $(NF_VMDIR)/rt/nfrt.c

$(BUILD)/runner_data.o: $(BUILD)/mfrun $(BUILD)/mfrun_window tools/embed.py
	$(PYTHON) tools/embed.py $(BUILD)/mfrun mf_runner $(BUILD)/runner_data.c
	$(PYTHON) tools/embed.py $(BUILD)/mfrun_window mf_window_runner $(BUILD)/window_data.c
	cat $(BUILD)/window_data.c >> $(BUILD)/runner_data.c
	$(CCOMP) -c -o $@ $(BUILD)/runner_data.c

$(BUILD)/nfas_lib.c: $(NF_TOOLS)/nfas.c
	mkdir -p $(BUILD)
	printf '#define main nfas_main\n#include "$(abspath $(NF_TOOLS))/nfas.c"\n' > $@

$(BUILD)/mfc: $(SRC) $(HDR) $(BUILD)/runner_data.o $(BUILD)/nfas_lib.c $(NF_TOOLS)/nf_file.c
	$(CCOMP) -O -Isrc -Ihost -I$(NF_TOOLS) -o $@ $(SRC) $(BUILD)/runner_data.o $(BUILD)/nfas_lib.c $(NF_TOOLS)/nf_file.c

$(BUILD)/mfc_asan: $(SRC) $(HDR) $(BUILD)/runner_data.o $(BUILD)/nfas_lib.c $(NF_TOOLS)/nf_file.c
	$(CLANG) -std=c11 -Wall -Wextra -g -fsanitize=address,undefined -fno-sanitize-recover=all -Isrc -Ihost -I$(NF_TOOLS) -o $@ $(SRC) $(BUILD)/runner_data.o $(BUILD)/nfas_lib.c $(NF_TOOLS)/nf_file.c

test: $(BUILD)/mfc $(BUILD)/mfc_asan $(BUILD)/nfas $(BUILD)/nfrun
	$(PYTHON) tests/check_docs.py $(SRC) host/mfrun.c host/mfwindow.c
	$(PYTHON) tests/parse.py $(BUILD)/mfc $(BUILD)/mfc_asan
	$(PYTHON) tests/check.py $(BUILD)/mfc $(BUILD)/mfc_asan
	$(PYTHON) tests/check_reference.py $(BUILD)/mfc
	$(PYTHON) tools/gen_internals.py --check
	$(PYTHON) tests/gen.py $(BUILD)/mfc $(BUILD)/mfc_asan
	$(PYTHON) tests/proofs.py $(BUILD)/mfc $(BUILD)/mfc_asan

# The proofs in the examples, checked by nanoFahr's prover: tools/proofs.py. It needs HOLDIR, and the prover, which is in nanoFahr's prover/.
PROVER ?= $(NANOFAHR)/prover

proofs: $(BUILD)/mfc
	$(PYTHON) tools/proofs.py $(BUILD)/mfc $(PROVER) examples/*.mfahr

clean:
	rm -rf $(BUILD)
