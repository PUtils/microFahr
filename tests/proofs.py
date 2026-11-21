#!/usr/bin/env python3
"""Checks mfc's side of the proofs, with no HOL4: proof items change nothing about the program, mfc --proofs keeps every item on its
own line, labels and functions in the slice are written as the slice's syntax trees, a function outside the slice is named with why,
and what is wrong is refused. make proofs checks the proofs themselves.

usage: proofs.py MFC [MFC ...]
"""
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

PROGRAM = """@W (16)
@my-label (3)

i64 add(i64 a, i64 b) {
    i64 c = a + b;
    ret c;
}

i64 loops(i64 in 0..100 n) {
    i64 s = 0;
    for (i64 k = 0; k < n; k++) {
        if (k == 3) {
            s = s - 1;
        } else if (k > 5) {
            s = s * -2;
        }
    }
    i64 in 0..10 j = 0;
    while (j < 5) {
        j++;
    }
    ret s;
}

i64 two() { ret 2; }

i64 early(i64 a) {
    if (a is Undefined) {
        ret 0;
    }
    ret 1;
}

i64 main() {
    i64 theorem = add(1, 2) else { ret 1; };
    ret theorem;
}
"""

ITEMS = """
// A comment above an item is the item's comment.
theorem add_adds(int a)
    ensures a + 0 == a
{
    have { x | x } == { x | x };   // braces inside are not program braces
}

example {
    assert W == 16;
}

spec num twice(num x) {
    return 2 * x;
}
"""

# What mfc --proofs writes for PROGRAM, line by line: an empty string is an empty line.
EXPECTED = {
    1: "import slice, sliceRules; spec num W() { return 16; }",
    4: "spec stmt add_body() { return Assign(2, Bin(Plus, Var(0), Var(1))); } spec exp add_result() { return Var(2); }",
    9: "spec cond loops_while1_test() { return Less(Var(2), Var(0)); } "
       "spec stmt loops_while1_body() { return Seq(If(Same(Var(2), Const(3)), Assign(1, Bin(Minus, Var(1), Const(1))), "
       "If(Less(Const(5), Var(2)), Assign(1, Bin(Times, Var(1), Const(-2))), Skip)), Assign(2, Bin(Plus, Var(2), Const(1)))); } "
       "spec cond loops_while2_test() { return Less(Var(3), Const(5)); } "
       "spec stmt loops_while2_body() { return Assign(3, Bin(Plus, Var(3), Const(1))); } "
       "spec stmt loops_body() { return Seq(Assign(1, Const(0)), Seq(Seq(Assign(2, Const(0)), "
       "While(loops_while1_test, loops_while1_body)), Seq(Assign(3, Const(0)), While(loops_while2_test, loops_while2_body)))); } "
       "spec exp loops_result() { return Var(1); }",
    25: "spec stmt two_body() { return Skip; } spec exp two_result() { return Const(2); }",
}

NOTES = [
    "x.mfahr:2: note: the label my-label is not a name in the prover, so proofs cannot use it",
    "x.mfahr:28: note: early is not in the proofs' slice: it tests something other than <, > or ==",
    "x.mfahr:35: note: main is not in the proofs' slice: it declares something other than an i64 with a value",
]

# A loop with clauses, and the same loop without them.
CLAUSED = """i64 count(i64 in 0..100 n) {
    i64 in 0..100 i = 0;
    i64 s = 0;
    while (i < n)
        invariant 0 <= i and i <= n
            and s == 2 * i   // a comment in a clause is dropped
        decreases n - i {
        i = i + 1;
        s = s + 2;
    }
    ret s;
}
i64 main() { ret 0; }
"""
UNCLAUSED = CLAUSED.replace("        invariant 0 <= i and i <= n\n", "").replace("            and s == 2 * i   // a comment in a clause is dropped\n", "") \
                   .replace("        decreases n - i {", "    {")
CLAUSE_LINE = ("spec bool count_while1_invariant(fn(num) -> value start, fn(num) -> value e) { return start(0) == e(0) and "
               "(exists int n, int i, int s where e(0) == Num(n) and e(1) == Num(i) and e(2) == Num(s) and "
               "(0 <= i and i <= n and s == 2 * i)); } "
               "spec int count_while1_measure(fn(num) -> value e) { return match (e(0)) { Num(n) => match (e(1)) { Num(i) => "
               "(n - i), Undefined => 0 }, Undefined => 0 }; } theorem count_while1_keeps(")

REFUSED = [
    ("i64 main() {\n    i64 x = 0;\n    invariant x == 0\n    ret x;\n}\n",
     "x.mfahr:3:5: error: an invariant or decreases goes between a loop's condition and its body"),
    ("theorem t(num a)\n    ensures a == a\n{\n    by simplify; }\ni64 main() { ret 0; }\n",
     "x.mfahr:1:1: error: this proof item has no line starting with } to end it"),
    ("i64 main() { ret 0; }\nexample {\n    assert true;\n  }\n",
     "x.mfahr:2:1: error: this proof item has no line starting with } to end it"),
]


def run(cmd, cwd):
    r = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True)
    return r.returncode, r.stdout, r.stderr


def check(mfc, bad):
    with tempfile.TemporaryDirectory() as d:
        def write(name, text):
            with open(os.path.join(d, name), "w") as f:
                f.write(text)

        write("plain.mfahr", PROGRAM)
        write("x.mfahr", PROGRAM + ITEMS)
        # The items change nothing about the program.
        for name in ["plain", "x"]:
            code, _, err = run([mfc, "--nfb", name + ".mfahr", "-o", name + ".nfb"], d)
            if code != 0:
                bad.append(f"{mfc}: {name}.mfahr does not compile: {err}")
                return
        if open(os.path.join(d, "plain.nfb"), "rb").read() != open(os.path.join(d, "x.nfb"), "rb").read():
            bad.append(f"{mfc}: a file with proof items compiles to different bytes than without them")
        # The proofs file, line for line.
        code, _, err = run([mfc, "--proofs", "x.fp", "x.mfahr"], d)
        if code != 0:
            bad.append(f"{mfc}: --proofs fails: {err}")
            return
        lines = open(os.path.join(d, "x.fp")).read().split("\n")
        source = (PROGRAM + ITEMS).split("\n")
        if len(lines) != len(source) + 1 and len(lines) != len(source):
            bad.append(f"{mfc}: x.fp has {len(lines)} lines, and x.mfahr {len(source)}")
        first_item = len(PROGRAM.split("\n"))
        for n, text in enumerate(source, 1):
            got = lines[n - 1] if n - 1 < len(lines) else None
            if n in EXPECTED:
                want = EXPECTED[n]
            elif n >= first_item:
                want = text.rstrip()   # every line of the items, and their comments, where they were
            else:
                want = ""
            if got != want:
                bad.append(f"{mfc}: x.fp line {n} is\n    {got!r}\n  and should be\n    {want!r}")
        for note in NOTES:
            if note not in err:
                bad.append(f"{mfc}: --proofs does not say {note!r}; it says:\n{err}")
        if err.count("note:") != len(NOTES):
            bad.append(f"{mfc}: --proofs gives other notes:\n{err}")
        # A program with a name inside a function, at the start of a line, that is an item word, is not an item.
        write("inside.mfahr", "i64 main() {\ni64 example = 3;\nexample = 4;\nret example;\n}\n")
        code, _, err = run([mfc, "--proofs", "inside.fp", "inside.mfahr"], d)
        if code != 0 or "example = 4" in open(os.path.join(d, "inside.fp")).read():
            bad.append(f"{mfc}: a name inside a function was taken for an item: {err}")
        # Refused.
        for text, message in REFUSED:
            write("x.mfahr", text)
            code, _, err = run([mfc, "--check", "x.mfahr"], d)
            if code != 1 or message not in err:
                bad.append(f"{mfc}: expected {message!r}, got status {code}:\n{err}")
        # Clauses change nothing about the program, and are written on the first clause's line.
        write("claused.mfahr", CLAUSED)
        write("unclaused.mfahr", UNCLAUSED)
        for name in ["claused", "unclaused"]:
            code, _, err = run([mfc, "--nfb", name + ".mfahr", "-o", name + ".nfb"], d)
            if code != 0:
                bad.append(f"{mfc}: {name}.mfahr does not compile: {err}")
                return
        if open(os.path.join(d, "claused.nfb"), "rb").read() != open(os.path.join(d, "unclaused.nfb"), "rb").read():
            bad.append(f"{mfc}: a loop with invariant and decreases compiles to different bytes than without them")
        code, _, err = run([mfc, "--proofs", "claused.fp", "claused.mfahr"], d)
        lines = open(os.path.join(d, "claused.fp")).read().split("\n") if code == 0 else []
        if code != 0 or len(lines) < 5 or not lines[4].startswith(CLAUSE_LINE) or "count_while1_terminates" not in lines[4] \
                or lines[5] != "" or lines[6] != "":
            bad.append(f"{mfc}: the clauses are not written as expected: {err}\n    " + "\n    ".join(l[:300] for l in lines[:8]))
        write("twice.mfahr", CLAUSED.replace("        decreases n - i {", "        decreases n - i\n        decreases n {"))
        code, _, err = run([mfc, "--proofs", "twice.fp", "twice.mfahr"], d)
        if code != 1 or "a loop has one decreases" not in err:
            bad.append(f"{mfc}: two decreases are not refused: {err}")
        code, _, err = run([mfc, "--proofs", "x.fp", "plain.mfahr", "x.mfahr"], d)
        if code != 2:
            bad.append(f"{mfc}: --proofs with two files should be refused as usage")


def main():
    bad = []
    for mfc in sys.argv[1:]:
        check(os.path.abspath(mfc), bad)
    if bad:
        print("FAIL proofs:\n  " + "\n  ".join(bad))
        return 1
    print(f"PASS proofs: items and loop clauses left out of the program, written line for line, functions, labels and invariants as the slice's data, "
          f"for {len(sys.argv) - 1} builds")
    return 0


if __name__ == "__main__":
    sys.exit(main())
