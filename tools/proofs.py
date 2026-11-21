#!/usr/bin/env python3
"""Checks the proofs in programs: for each .mfahr file with a spec, theorem or example item, mfc --proofs writes them, with the
program's labels and its functions inside the slice, to a .fp file, and nanoFahr's prover elaborates it, so that HOL4's kernel
checks every theorem and evaluates every example. A failed proof fails, at its .mfahr line. So does a theorem that rests on an
oracle or an axiom. Each file's proofs are also written as a page to read, build/proofs/NAME/NAME.html.

usage: proofs.py MFC PROVER_DIR FILE.mfahr...
HOLDIR is HOL4's directory. One Holmake job, as another HOL build may be running.
"""
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ITEM = re.compile(r"^(spec|theorem|example)\b", re.M)

SCRIPT = """(* Written by tools/proofs.py: {fp}, from {src}, handed to nanoFahr's prover. *)
Theory {thy}
Ancestors
  slice sliceRules
Libs
  fpElab fpRender

val results = fpElab.load_file "{fp}" handle Fail msg => (print msg; raise Fail "a proof did not go through")

(* The program with its proofs as a page to read: each theorem with what it rests on, its proof folded, and the goal of each step. *)
val _ = fpRender.write_program "{fp}" "{program}" results "{page}"

(* No theorem may rest on an oracle or an axiom. *)
val _ = List.app (fn fpElab.Proved (n, th) =>
                       let val (oracles, axioms) = Tag.dest_tag (Thm.tag th)
                       in if List.filter (fn t => t <> "DISK_THM") oracles @ axioms = [] then ()
                          else raise Fail (n ^ " rests on an oracle or an axiom")
                       end
                   | _ => ()) results
"""


def shown(path):
    """A path as a message shows it: from the repository's root when it is inside it."""
    rel = os.path.relpath(os.path.abspath(path), ROOT)
    return path if rel.startswith("..") else rel


def run(cmd, cwd=None):
    r = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True)
    return r.returncode, r.stdout + r.stderr


def main():
    if len(sys.argv) < 4:
        print(__doc__)
        return 2
    mfc, prover = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
    holdir = os.environ.get("HOLDIR")
    if not holdir:
        print("FAIL proofs: set HOLDIR to HOL4's directory")
        return 1
    holmake = os.path.join(holdir, "bin", "Holmake")
    proof = os.path.join(ROOT, "proof")
    # The slice's semantics and rules, and the prover's elaborator: built in their own directories first.
    for where, target in [(proof, "sliceRulesTheory"), (prover, "fpElab.uo")]:
        code, out = run([holmake, "-j1", "--no_prereqs", target], cwd=where)
        if code != 0:
            print(f"FAIL proofs: building {target} in {where}:\n{out}")
            return 1
    failed = 0
    checked = 0
    for src in sys.argv[3:]:
        with open(src) as f:
            if not ITEM.search(f.read()):
                continue
        name = os.path.splitext(os.path.basename(src))[0]
        thy = re.sub(r"\W", "_", name) + "Proof"
        out_dir = os.path.join(ROOT, "build", "proofs", name)
        os.makedirs(out_dir, exist_ok=True)
        fp = name + ".fp"
        code, out = run([mfc, "--proofs", os.path.join(out_dir, fp), src])
        if code != 0:
            print(f"FAIL proofs: {src}: mfc --proofs:\n{out}")
            failed += 1
            continue
        notes = out.strip()
        with open(os.path.join(out_dir, "Holmakefile"), "w") as f:
            f.write(f"INCLUDES = {prover} {proof}\n\n{thy}Theory.sml: {fp}\n")
        with open(os.path.join(out_dir, thy + "Script.sml"), "w") as f:
            f.write(SCRIPT.format(fp=fp, src=shown(src), thy=thy, page=name + ".html", program=os.path.abspath(src)))
        code, out = run([holmake, "-j1", "--no_prereqs", thy + "Theory"], cwd=out_dir)
        log = os.path.join(out_dir, ".hol", "logs", thy + "Theory")
        text = open(log).read() if os.path.exists(log) else out
        done = re.findall(r"^  (spec|theorem|example) +(.*)$", text, re.M)
        if code != 0:
            # The prover's message names the .fp line, which is the .mfahr line.
            m = re.search(r"^" + re.escape(fp) + r":(\d+): (.*?)\n(?:error in|Uncaught|\Z)", text, re.S | re.M)
            why = (shown(src) + ":" + m.group(1) + ": " + m.group(2).rstrip()) if m else text[-3000:]
            print(f"FAIL proofs: {why}")
            failed += 1
            continue
        checked += 1
        theorems = [n for k, n in done if k == "theorem"]
        examples = [n for k, n in done if k == "example"]
        def count(n, what):
            return f"{n} {what}" + ("" if n == 1 else "s")
        print(f"PASS proofs: {shown(src)}: {count(len(theorems), 'theorem')} proved by HOL4's kernel "
              f"({', '.join(theorems)}), {count(len(examples), 'example')} evaluated, no oracle or axiom; "
              f"read them at {shown(os.path.join(out_dir, name + '.html'))}")
        if notes:
            print("  " + notes.replace("\n", "\n  "))
    if failed:
        return 1
    if checked == 0:
        print("FAIL proofs: no file had a proof, so this checked nothing")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
