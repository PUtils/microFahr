#!/usr/bin/env python3
"""Plants one bug at a time in a scratch copy of the checker and requires the tests to notice. A rule the tests would not miss has
not been shown to be tested.

usage: mutation.py [scratch-dir]
"""
import os
import shutil
import subprocess
import sys
import tempfile

BUGS = [
    ("index range ignored", "if (!idx.has_range || idx.lo < 0 || idx.hi >= array->len) {", "if (0) {"),
    ("index upper off by one", "idx.hi >= array->len", "idx.hi > array->len"),
    ("index lower ignored", "!idx.has_range || idx.lo < 0 || idx.hi", "!idx.has_range || idx.hi"),
    ("proof not required", "    if (!v->proved) {\n        char message[200];", "    if (0) {\n        char message[200];"),
    ("divisor not checked", "if (!b->proved || !b->has_range || (b->lo <= 0 && b->hi >= 0)) {", "if (0) {"),
    ("written variables kept after an if", "    forget_written(c, n);\n    if (ends_flow(n->b)) {", "    if (ends_flow(n->b)) {"),
    ("calls forget nothing", "    for (i = 0; i < c->var_count; i = i + 1) {\n        if (c->vars[i].is_global ||", "    for (i = 0; i < 0; i = i + 1) {\n        if (c->vars[i].is_global ||"),
    ("signed arithmetic always proved", "            value_of_type(out, t, 0);\n        }\n    }\n}", "            value_of_type(out, t, 1);\n        }\n    }\n}"),
    ("loop body may write its counter", "if (dir == 0 || writes_var(c, n->d, name)) {", "if (dir == 0) {"),
    ("loop may step past its type", "&& ((strcmp(op, \"<=\") == 0 && limit.hi >= thi) || (strcmp(op, \">=\") == 0 && limit.lo <= tlo))) {", "&& 0) {"),
    ("u64 loop may wrap", "if (var->type->kind == TY_U64 && strcmp(op, \">=\") == 0 && limit.has_range && limit.lo <= 0) {", "if (0) {"),
    ("read-only ignored", "if (owner != NULL && owner->read_only) {\n        err(c, n->a, \"this is read-only here\", root);\n    }\n    check_handled_value", "check_handled_value"),
    ("implicit conversions allowed", "    if (!type_equal(v->type, want)) {", "    if (0) {"),
    ("else may fall through", "if (!ends_flow(stmt->c)) {", "if (0) {"),
    ("literal not range checked", "if (v->lo < lo || v->hi > hi) {", "if (0) {"),
    ("aliasing allowed", "if (r2 != NULL && strcmp(r2, root) == 0) {", "if (0) {"),
    ("not does not flip what is learned", "learn(c, cond->a, !sense);", "learn(c, cond->a, sense);"),
    ("a failed test proves something", "if (!sense && cond->a->kind == N_NAME) {", "if (cond->a->kind == N_NAME) {"),
    ("and learns when false", "            if (sense) {\n                learn(c, cond->a, 1);\n                learn(c, cond->b, 1);", "            {\n                learn(c, cond->a, 1);\n                learn(c, cond->b, 1);"),
    ("or learns when true", "            if (!sense) {\n                learn(c, cond->a, 0);\n                learn(c, cond->b, 0);", "            {\n                learn(c, cond->a, 0);\n                learn(c, cond->b, 0);"),
    ("a comparison is not flipped", "sense ? FLIP[i][0] : FLIP[i][1]", "FLIP[i][0]"),
    ("the wrong array's length is accepted", "|| strcmp(idx.below, root) != 0 ", ""),
    ("free keeps the pointer proved", "        if (v != NULL) {\n            forget_var(v);\n        }\n        after_call(c);\n        return;", "        return;"),
    ("a skip anywhere", "} else if (!can_be_undefined(c->return_type)) {", "} else if (0) {"),
]


def main():
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    scratch = sys.argv[1] if len(sys.argv) > 1 else tempfile.mkdtemp(prefix="mf_mutation")
    work = os.path.join(scratch, "work")
    shutil.rmtree(work, ignore_errors=True)
    shutil.copytree(root, work, ignore=shutil.ignore_patterns(".git", "build"))
    if subprocess.run(["make", "test"], cwd=work, capture_output=True).returncode != 0:
        print("FAIL baseline: the tests must pass first")
        return 1
    path = os.path.join(work, "src", "check.c")
    with open(path) as f:
        source = f.read()
    survived = []
    for name, old, new in BUGS:
        if source.count(old) != 1:
            print(f"FAIL {name}: its text appears {source.count(old)} times")
            return 1
        with open(path, "w") as f:
            f.write(source.replace(old, new))
        if subprocess.run(["make", "test"], cwd=work, capture_output=True).returncode == 0:
            survived.append(name)
    with open(path, "w") as f:
        f.write(source)
    if subprocess.run(["make", "test"], cwd=work, capture_output=True).returncode != 0:
        print("FAIL control: the restored copy does not pass")
        return 1
    print(f"{len(BUGS) - len(survived)} of {len(BUGS)} caught")
    if survived:
        print("FAIL survived:\n  " + "\n  ".join(survived))
        return 1
    print("PASS mutation")
    return 0


if __name__ == "__main__":
    sys.exit(main())
