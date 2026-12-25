# mfc is built with CompCert, from nanoFahr's opam switch: eval "$(opam env --switch=nanofahr-vst)"
#
# The machine inside every program mfc builds is nanoFahr's runner, hol/vm/nfrun.pnk: its loader and the VM, vm.pnk and float.pnk, proved
# in HOL4. It is the Arm64 code nanoFahr compiles in the logic, hol/vm/compiled/nfrun_compiled.S, which nfrun_compiled_correct is about,
# when nanoFahr has built it. Otherwise cake, from CAKE, compiles the same Pancake, as nanoFahr's tests do. host/mfrun.c is its C side,
# in place of nanoFahr's hol/vm/rt/nfrt.c, and is built with clang, as the compiled code is assembled. clang also builds the window's
# host code, as raylib cannot go through CompCert, and a sanitizer build of the tests, as CompCert has no sanitizers. That one never ships.
#
# For mfc --target web, mfc also carries nanoFahr's proved web runner, hol/wasm/runner/nfrun.wasm, whose bytes nfrun_file_correct is
# about, with host/web/proved.html and host/web/coi.js, the page and service worker of --web worker and jspi. For --web c, it carries
# nanoFahr's web/nfweb.c around the C VM in web/nf_vm.c, built as WebAssembly with no C library, and the page in host/web/page.html. That
# VM is not proved: nanoFahr's web/README.md says how it is tested.

CCOMP  ?= ccomp
CLANG  ?= clang
PYTHON ?= python3
BUILD   = build
SRC     = src/main.c src/lex.c src/parse.c src/check.c src/gen.c src/proofs.c
HDR     = src/lex.h src/ast.h host/mfrun.h

# mfc carries nanoFahr's assembler, tools/nfas.c, and its runner inside itself. Tested against nanoFahr's main at 36337e9; --target web
# needs nanoFahr's web/ as well.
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

# A clang with the WebAssembly target and linker, for the web runner: emscripten's has both.
WASM_CC ?= $(shell em-config LLVM_ROOT 2>/dev/null)/clang
NF_WEB   = $(NANOFAHR)/web
NF_WASM  = $(NANOFAHR)/hol/wasm/runner
WEB_SRC  = $(NF_WEB)/nfweb.c $(NF_WEB)/nf_vm.c $(NF_WEB)/nf_sqrt.c $(NF_TOOLS)/nf_file.c

# Linked statically, so a built program needs nothing installed.
RAYLIB      ?= /opt/homebrew
RAYLIB_LIBS ?= -framework Cocoa -framework IOKit -framework OpenGL -framework CoreVideo -framework CoreAudio -framework AudioToolbox

# fahrdraw, for the draw runner (mfrun_draw): only its header, for the fd_check / fd_raster types. The prebuilt libfahrdraw.a is NOT
# linked here: it is a CakeML program that defines its own cml_main and shares one cml_heap / cml_stack, and so collides with the
# nanoFahr runner's CakeML runtime (duplicate cml_main, cake_* symbols). FAHRGPU_RASTER, when set, is the collision-free object or
# archive giving the proved draw base -- fd_init / fd_check / fd_raster co-compiled with the runner as one Pancake module, ENOUGH!
# slice-3 piece 2. Without it, host/mfdraw_stub.c stands in so the variant still links and exercises the capability-14 dispatch.
FAHRDRAW       ?= ../fahrdraw
FAHRGPU_RASTER ?=
ifeq ($(FAHRGPU_RASTER),)
MF_DRAW_BASE = host/mfdraw_stub.c
else
MF_DRAW_BASE = $(FAHRGPU_RASTER)
endif

.PHONY: all test clean install proofs

# First, so that a bare make builds and never installs.
all: $(BUILD)/mfc

# PREFIX=/opt/homebrew needs no sudo on a Mac with Homebrew.
PREFIX ?= /usr/local

install: $(BUILD)/mfc
	mkdir -p $(DESTDIR)$(PREFIX)/bin $(DESTDIR)$(PREFIX)/share/man/man1
	cp $(BUILD)/mfc $(DESTDIR)$(PREFIX)/bin/mfc
	cp man/mfc.1 $(DESTDIR)$(PREFIX)/share/man/man1/mfc.1

$(BUILD)/nfrun_cake.S: $(NF_VMDIR)/vm.pnk $(NF_VMDIR)/float.pnk $(NF_VMDIR)/fast.pnk $(NF_VMDIR)/nfrun.pnk
	mkdir -p $(BUILD)
	cat $^ | sed 's/TOPADDR/(@base + $(NF_TOP))/' > $(BUILD)/nfrun_all.pnk
	"$(CAKE)/cake" --pancake --target=arm8 < $(BUILD)/nfrun_all.pnk > $@

$(BUILD)/mfrun: host/mfrun.c host/mfrun.h $(NFRUN_S)
	mkdir -p $(BUILD)
	$(CLANG) -std=c11 -O2 -Wall -Wextra $(NFRUN_DEF) -Ihost -o $@ $(NFRUN_S) host/mfrun.c

$(BUILD)/mfrun_window: host/mfrun.c host/mfrun.h host/mfwindow.c host/mfwindow.h $(NFRUN_S)
	mkdir -p $(BUILD)
	$(CLANG) -std=c11 -O2 -Wall -Wextra -DMF_WINDOW $(NFRUN_DEF) -Ihost -I$(RAYLIB)/include -o $@ $(NFRUN_S) host/mfrun.c host/mfwindow.c $(RAYLIB)/lib/libraylib.a $(RAYLIB_LIBS)

# The draw runner: like mfrun_window, the default runner plus one opt-in capability. It offers capability 14, FahrGPU rendering, through
# host/mfdraw.c, linking the proved draw base (FAHRGPU_RASTER, or the host/mfdraw_stub.c placeholder until piece 2 ships). The base
# mfrun is untouched and stays byte-identical. frc, not mfc, appends a program's bytecode to this variant.
$(BUILD)/mfrun_draw: host/mfrun.c host/mfrun.h host/mfdraw.c host/mfdraw.h $(MF_DRAW_BASE) $(NFRUN_S)
	mkdir -p $(BUILD)
	$(CLANG) -std=c11 -O2 -Wall -Wextra -DMF_DRAW $(NFRUN_DEF) -Ihost -I$(FAHRDRAW)/include -o $@ \
	  $(NFRUN_S) host/mfrun.c host/mfdraw.c $(MF_DRAW_BASE)

# The window runner with host/mfrecord.c in place of the window, for tests/web.py: it writes frame hashes and needs no display.
$(BUILD)/mfrun_record: host/mfrun.c host/mfrun.h host/mfrecord.c host/mfwindow.h $(NFRUN_S)
	mkdir -p $(BUILD)
	$(CLANG) -std=c11 -O2 -Wall -Wextra -DMF_WINDOW $(NFRUN_DEF) -Ihost -o $@ $(NFRUN_S) host/mfrun.c host/mfrecord.c

# nanoFahr's own assembler and runner, which the tests compare against.
$(BUILD)/nfas: $(NF_TOOLS)/nfas.c $(NF_TOOLS)/nf_file.c $(NF_TOOLS)/nf_file.h $(NF_TOOLS)/nf_crypto.c $(NF_TOOLS)/nf_crypto.h
	mkdir -p $(BUILD)
	$(CLANG) -std=c11 -O2 -I$(NF_TOOLS) -o $@ $(NF_TOOLS)/nfas.c $(NF_TOOLS)/nf_file.c $(NF_TOOLS)/nf_crypto.c

$(BUILD)/nfrun: $(NFRUN_S) $(NF_VMDIR)/rt/nfrt.c
	mkdir -p $(BUILD)
	$(CLANG) -std=c11 -O2 -o $@ $(NFRUN_S) $(NF_VMDIR)/rt/nfrt.c

# No C library: the module imports only the page's three host functions, which host/web/page.html gives it.
$(BUILD)/nfweb.wasm: $(WEB_SRC) $(NF_WEB)/nf_vm.h $(NF_TOOLS)/nf_file.h
	mkdir -p $(BUILD)
	"$(WASM_CC)" --target=wasm32 -std=c11 -O2 -ffp-contract=off -ffreestanding -nostdlib -Wall -Wextra -Werror -I$(NF_WEB) -I$(NF_TOOLS) \
	  -Wl,--no-entry -Wl,--export-memory -Wl,--strip-all -o $@ $(WEB_SRC)

$(BUILD)/runner_data.o: $(BUILD)/mfrun $(BUILD)/mfrun_window $(BUILD)/nfweb.wasm host/web/page.html $(NF_WASM)/nfrun.wasm \
                        host/web/proved.html host/web/coi.js tools/embed.py
	$(PYTHON) tools/embed.py $(BUILD)/mfrun mf_runner $(BUILD)/runner_data.c
	$(PYTHON) tools/embed.py $(BUILD)/mfrun_window mf_window_runner $(BUILD)/window_data.c
	cat $(BUILD)/window_data.c >> $(BUILD)/runner_data.c
	$(PYTHON) tools/embed.py $(BUILD)/nfweb.wasm mf_web_runner $(BUILD)/web_data.c
	cat $(BUILD)/web_data.c >> $(BUILD)/runner_data.c
	$(PYTHON) tools/embed.py host/web/page.html mf_web_page $(BUILD)/web_data.c
	cat $(BUILD)/web_data.c >> $(BUILD)/runner_data.c
	$(PYTHON) tools/embed.py $(NF_WASM)/nfrun.wasm mf_proved_runner $(BUILD)/web_data.c
	cat $(BUILD)/web_data.c >> $(BUILD)/runner_data.c
	$(PYTHON) tools/embed.py host/web/proved.html mf_proved_page $(BUILD)/web_data.c
	cat $(BUILD)/web_data.c >> $(BUILD)/runner_data.c
	$(PYTHON) tools/embed.py host/web/coi.js mf_coi $(BUILD)/web_data.c
	cat $(BUILD)/web_data.c >> $(BUILD)/runner_data.c
	$(CCOMP) -c -o $@ $(BUILD)/runner_data.c

$(BUILD)/nfas_lib.c: $(NF_TOOLS)/nfas.c
	mkdir -p $(BUILD)
	printf '#define main nfas_main\n#include "$(abspath $(NF_TOOLS))/nfas.c"\n' > $@

$(BUILD)/mfc: $(SRC) $(HDR) $(NF_WASM)/nfrun_wasm.h $(BUILD)/runner_data.o $(BUILD)/nfas_lib.c $(NF_TOOLS)/nf_file.c $(NF_TOOLS)/nf_crypto.c
	$(CCOMP) -O -Isrc -Ihost -I$(NF_TOOLS) -I$(NF_WASM) -o $@ $(SRC) $(BUILD)/runner_data.o $(BUILD)/nfas_lib.c $(NF_TOOLS)/nf_file.c $(NF_TOOLS)/nf_crypto.c

$(BUILD)/mfc_asan: $(SRC) $(HDR) $(NF_WASM)/nfrun_wasm.h $(BUILD)/runner_data.o $(BUILD)/nfas_lib.c $(NF_TOOLS)/nf_file.c $(NF_TOOLS)/nf_crypto.c
	$(CLANG) -std=c11 -Wall -Wextra -g -fsanitize=address,undefined -fno-sanitize-recover=all -Isrc -Ihost -I$(NF_TOOLS) -I$(NF_WASM) -o $@ $(SRC) $(BUILD)/runner_data.o $(BUILD)/nfas_lib.c $(NF_TOOLS)/nf_file.c $(NF_TOOLS)/nf_crypto.c

test: $(BUILD)/mfc $(BUILD)/mfc_asan $(BUILD)/nfas $(BUILD)/nfrun $(BUILD)/mfrun $(BUILD)/mfrun_record
	$(PYTHON) tests/check_docs.py $(SRC) host/mfrun.c host/mfwindow.c host/mfrecord.c host/mfdraw.c host/mfdraw_stub.c
	$(PYTHON) tests/host_caps.py $(BUILD)/nfas $(BUILD)/mfrun
	$(PYTHON) tests/host_fs.py $(BUILD)/nfas $(BUILD)/mfrun
	$(PYTHON) tests/host_net.py $(BUILD)/nfas $(BUILD)/mfrun
	$(PYTHON) tests/parse.py $(BUILD)/mfc $(BUILD)/mfc_asan
	$(PYTHON) tests/check.py $(BUILD)/mfc $(BUILD)/mfc_asan
	$(PYTHON) tests/check_reference.py $(BUILD)/mfc
	$(PYTHON) tools/gen_internals.py --check
	$(PYTHON) tests/gen.py $(BUILD)/mfc $(BUILD)/mfc_asan
	$(PYTHON) tests/proofs.py $(BUILD)/mfc $(BUILD)/mfc_asan
	$(PYTHON) tests/web.py $(BUILD)/mfc $(BUILD)/mfrun_record

# The proofs in the examples, checked by nanoFahr's prover: tools/proofs.py. It needs HOLDIR, and the prover, which is in nanoFahr's prover/.
PROVER ?= $(NANOFAHR)/prover

proofs: $(BUILD)/mfc
	$(PYTHON) tools/proofs.py $(BUILD)/mfc $(PROVER) examples/*.mfahr

clean:
	rm -rf $(BUILD)
