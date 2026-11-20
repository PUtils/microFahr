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
    "x.fahr:2: note: the label my-label is not a name in the prover, so proofs cannot use it",
    "x.fahr:28: note: early is not in the proofs' slice: it tests something other than <, > or ==",
    "x.fahr:35: note: main is not in the proofs' slice: it declares something other than an i64 with a value",
]

REFUSED = [
    ("theorem t(num a)\n    ensures a == a\n{\n    by simplify; }\ni64 main() { ret 0; }\n",
     "x.fahr:1:1: error: this proof item has no line starting with } to end it"),
    ("i64 main() { ret 0; }\nexample {\n    assert true;\n  }\n",
     "x.fahr:2:1: error: this proof item has no line starting with } to end it"),
]


def run(cmd, cwd):
    r = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True)
    return r.returncode, r.stdout, r.stderr


def check(mfc, bad):
    with tempfile.TemporaryDirectory() as d:
        def write(name, text):
            with open(os.path.join(d, name), "w") as f:
                f.write(text)

        write("plain.fahr", PROGRAM)
        write("x.fahr", PROGRAM + ITEMS)
        # The items change nothing about the program.
        for name in ["plain", "x"]:
            code, _, err = run([mfc, "--nfb", name + ".fahr", "-o", name + ".nfb"], d)
            if code != 0:
                bad.append(f"{mfc}: {name}.fahr does not compile: {err}")
                return
        if open(os.path.join(d, "plain.nfb"), "rb").read() != open(os.path.join(d, "x.nfb"), "rb").read():
            bad.append(f"{mfc}: a file with proof items compiles to different bytes than without them")
        # The proofs file, line for line.
        code, _, err = run([mfc, "--proofs", "x.fp", "x.fahr"], d)
        if code != 0:
            bad.append(f"{mfc}: --proofs fails: {err}")
            return
        lines = open(os.path.join(d, "x.fp")).read().split("\n")
        source = (PROGRAM + ITEMS).split("\n")
        if len(lines) != len(source) + 1 and len(lines) != len(source):
            bad.append(f"{mfc}: x.fp has {len(lines)} lines, and x.fahr {len(source)}")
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
        write("inside.fahr", "i64 main() {\ni64 example = 3;\nexample = 4;\nret example;\n}\n")
        code, _, err = run([mfc, "--proofs", "inside.fp", "inside.fahr"], d)
        if code != 0 or "example = 4" in open(os.path.join(d, "inside.fp")).read():
            bad.append(f"{mfc}: a name inside a function was taken for an item: {err}")
        # Refused.
        for text, message in REFUSED:
            write("x.fahr", text)
            code, _, err = run([mfc, "--check", "x.fahr"], d)
            if code != 1 or message not in err:
                bad.append(f"{mfc}: expected {message!r}, got status {code}:\n{err}")
        code, _, err = run([mfc, "--proofs", "x.fp", "plain.fahr", "x.fahr"], d)
        if code != 2:
            bad.append(f"{mfc}: --proofs with two files should be refused as usage")


def main():
    bad = []
    for mfc in sys.argv[1:]:
        check(os.path.abspath(mfc), bad)
    if bad:
        print("FAIL proofs:\n  " + "\n  ".join(bad))
        return 1
    print(f"PASS proofs: items left out of the program, written line for line, functions and labels as the slice's data, "
          f"for {len(sys.argv) - 1} builds")
    return 0


if __name__ == "__main__":
    sys.exit(main())
