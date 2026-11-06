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
    ("divisor not checked", "if (!b_big && (!b->proved || !b->has_range || (b->lo <= 0 && b->hi >= 0))) {", "if (0) {"),
    ("written variables kept after an if", "    forget_written(c, n);\n    /* A variable has a value afterwards", "    /* A variable has a value afterwards"),
    ("calls forget nothing", "    for (i = 0; i < c->var_count; i = i + 1) {\n        if (c->vars[i].is_global ||", "    for (i = 0; i < 0; i = i + 1) {\n        if (c->vars[i].is_global ||"),
    ("signed arithmetic always proved", "            value_of_type(out, t, 0);\n        }\n    }\n}", "            value_of_type(out, t, 1);\n        }\n    }\n}"),
    ("loop body may write its counter", "if (dir == 0 || writes_var(c, n->d, name)) {", "if (dir == 0) {"),
    ("loop may step past its type", "&& ((strcmp(op, \"<=\") == 0 && limit.hi >= thi) || (strcmp(op, \">=\") == 0 && limit.lo <= tlo))) {", "&& 0) {"),
    ("u64 loop may wrap", "if (var->type->kind == TY_U64 && strcmp(op, \">=\") == 0 && limit.has_range && limit.lo <= 0) {", "if (0) {"),
    ("read-only ignored", "if (owner != NULL && owner->read_only) {\n        err(c, n->a, \"this is read-only here\", root);\n    }\n    if (through_pointer(n->a)", "if (through_pointer(n->a)"),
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
    ("reading with no value allowed", "if (!var->has_value) {", "if (0) {"),
    ("one branch counts as every path", "(then_vals[i] && else_vals[i])", "(then_vals[i] || else_vals[i])"),
    ("an else block counts as a value", "            memcpy(c->vars, saved, (size_t)count * sizeof(Var));\n            free(saved);\n        } else if", "            free(saved);\n        } else if"),
    # Range types.
    ("a range type can be Undefined", "if (t->has_range) {\n        return 0;\n    }\n    return is_signed(t)", "if (0) {\n        return 0;\n    }\n    return is_signed(t)"),
    ("a write into a range is not checked", "if (!v->proved || !v->has_range || v->lo < want->lo || v->hi > want->hi) {", "if (0) {"),
    ("a write may pass a range's top by one", "v->lo < want->lo || v->hi > want->hi) {", "v->lo < want->lo || v->hi > want->hi + 1) {"),
    ("a write may pass a range's bottom by one", "v->lo < want->lo || v->hi > want->hi) {", "v->lo < want->lo - 1 || v->hi > want->hi) {"),
    ("a range includes its end", "base->hi = to - 1;", "base->hi = to;"),
    ("cleared memory may leave a range", "return !t->has_range || (t->lo <= 0 && t->hi >= 0);", "return 1;"),
    ("an edit borrow may widen a range", "if (edit || p->kind == TY_ARRAY || p->kind == TY_PTR) {", "if (p->kind == TY_ARRAY || p->kind == TY_PTR) {"),
    ("a read borrow may narrow a range", "return inner->has_range && inner->lo >= outer->lo && inner->hi <= outer->hi;", "return 1;"),
    ("elements and targets ignore ranges", "if (a->kind != b->kind || a->has_range != b->has_range || (a->has_range && (a->lo != b->lo || a->hi != b->hi))) {", "if (a->kind != b->kind) {"),
    ("++ may step out of a range", "if (v.type->has_range) {\n        static char", "if (0) {\n        static char"),
    ("arithmetic keeps a range", "    a->type = plain(a->type);\n    b->type = plain(b->type);\n", ""),
    ("a comparison keeps a range", "        a.type = plain(a.type);\n        b.type = plain(b.type);\n", ""),
    ("a host takes a range", "if (n->kind == N_HOST && type_has_range(p->type)) {", "if (0) {"),
    ("a host returns a range", "if (n->kind == N_HOST && type_has_range(n->a->type)) {", "if (0) {"),
    ("a struct's ranged field is not seen", "if (f->type != NULL && type_has_range(f->type)) {", "if (0) {"),
    ("a global starts outside its range", "if (n->b == NULL && !zero_fits(n->type)) {", "if (0) {"),
    ("a field starts outside its range", "if (!zero_fits(f->type)) {", "if (0) {"),
    ("alloc starts outside its range", "if (!zero_fits(elem)) {", "if (0) {"),
    ("elements start outside their range", "if (count > 0 && !zero_fits(base)) {", "if (0) {"),
    ("a literal ignores a range", "if (t->has_range) {\n        *lo = t->lo;", "if (0) {\n        *lo = t->lo;"),
    ("an i64 range is not known", "(t->kind != TY_I64 || t->has_range)", "t->kind != TY_I64"),
    ("a large literal fits a u64 range", "if (want->kind != TY_U64 || want->has_range) {", "if (want->kind != TY_U64) {"),
    ("a literal ignores a u64 range", "} else if (want->kind == TY_U64 && !want->has_range) {", "} else if (want->kind == TY_U64) {"),
    ("a modulo type has a range", "if (base->modulo) {\n            err(c, n, \"a modulo type wraps", "if (0) {\n            err(c, n, \"a modulo type wraps"),
    ("an empty range", "if (to <= from) {", "if (to < from) {"),
    ("a range passes its type's top", "if (from < tlo || to - 1 > thi) {", "if (from < tlo || to - 2 > thi) {"),
    ("a range passes its type's bottom", "if (from < tlo || to - 1 > thi) {", "if (from < tlo - 1 || to - 1 > thi) {"),
    ("a local's address allowed", "if (owner == NULL || !owner->is_global) {", "if (owner == NULL) {"),
    ("following an unproved pointer", "require_proved(c, n->a, &v, \"as a pointer\");\n        value_of_type(out, v.type->elem, 0);", "value_of_type(out, v.type->elem, 0);"),
    ("an index stays below a global's length after a call", "if (array == NULL || array->is_global || array->type->kind == TY_PTR) {", "if (0) {"),
    ("an address through a pointer allowed", "if (w->a->type->kind == TY_PTR) {", "if (0) {"),
    ("free takes any pointer", "if (p.type->elem->kind != TY_ARRAY || p.type->elem->len >= 0) {", "if (0) {"),
    ("a borrow goes to a function that frees", "if (param->flag != PASS_VALUE && !is_host && def->may_free) {", "if (0) {"),
    ("what a function calls does not count as freeing", "if (f->kind == N_FUNC && !f->may_free && calls_free(c, f->c)) {", "if (0) {"),
    ("freeing through what is called is only seen one level down", "        changed = 0;\n        for (f = c->program->a; f != NULL; f = f->next) {\n            if (f->kind == N_FUNC && !f->may_free && calls_free(c, f->c)) {\n                f->may_free = 1;\n                changed = 1;", "        changed = 0;\n        for (f = c->program->a; f != NULL; f = f->next) {\n            if (f->kind == N_FUNC && !f->may_free && calls_free(c, f->c)) {\n                f->may_free = 1;"),
    ("another argument can free a borrow", "if (other != arg && expr_may_free(c, other)) {", "if (0) {"),
    ("a value can free what the assignment points at", "if (through_pointer(n->a) && expr_may_free(c, n->b)) {", "if (0) {"),
    ("an index can free what it indexes", "if (through_pointer(n) && expr_may_free(c, n->b)) {", "if (0) {"),
    ("unsigned arithmetic may wrap unproved", "} else if (is_unsigned(t) && !t->modulo && !c->wrapping) {", "} else if (0) {"),
    ("unsigned ++ may wrap unproved", "    if (is_unsigned(v.type) && !v.type->modulo) {\n        err(c, n->a, \"this could wrap", "    if (0) {\n        err(c, n->a, \"this could wrap"),
    ("wrapping reaches into an index", "    if (!is_arith(n)) {\n        c->wrapping = 0;\n    }", "    if (0) {\n        c->wrapping = 0;\n    }"),
    ("recursion allowed", "                if (state[def->value] == 1) {", "                if (0) {"),
    ("recursion through others allowed", "                if (state[def->value] == 0) {\n                    state[def->value] = 1;\n                    visit_calls(c, def->c, state);\n                    state[def->value] = 2;\n                }", ""),
    ("a skip anywhere", "} else if (!can_be_undefined(c->return_type)) {", "} else if (0) {"),
]

GEN_BUGS = [
    ("free does not raise the generation", "    op3(g, \"add\", 5, 5, 2);\n    mem(g, \"store64\", 5, 4, 0);\n    li(g, 2, 16);", "    mem(g, \"store64\", 5, 4, 0);\n    li(g, 2, 16);"),
    ("a used block is not cleared", "    branch(g, 5, more);\n    jump(g, wiped);\n", "    jump(g, wiped);\n"),
    ("else does not test whether a pointer is alive", "if (want->kind == TY_PTR) {\n            int handle", "if (0) {\n            int handle"),
    ("is ignores the generation", "    op3(g, \"eq\", 0, 2, 3);\n    li(g, 4, 1);\n    op3(g, \"xor\", 0, 0, 4);\n", "    li(g, 0, 0);\n"),
    ("a cleared pointer is alive", "    li(g, 0, 1);\n    branch(g, 1, not_zero);\n    jump(g, done);\n", "    jump(g, not_zero);\n"),
    ("a generation wraps instead of retiring", "    op3(g, \"eq\", 0, 3, 2);\n    branch(g, 0, retire);\n", ""),
    ("alloc takes a negative count", "    op3(g, \"slt\", 3, 1, 0);\n    branch(g, 3, bad);\n", ""),
    ("alloc's size overflows", "op3(g, \"cmul\", 3, 1, 2);", "op3(g, \"mul\", 3, 1, 2);"),
    ("the heap's end is not checked", "    op3(g, \"ltu\", 2, 2, 3);\n    branch(g, 2, bad);\n", ""),
    ("the generation is not stripped", "    li(g, 12, 64 - GEN_SHIFT);\n    op3(g, \"shl\", reg, reg, 12);\n    op3(g, \"shr\", reg, reg, 12);\n", ""),
    ("a free list keeps a block it gave out", "    mem(g, \"store64\", 3, 4, 0);\n    li(g, 3, HEADER);", "    li(g, 3, HEADER);"),
    ("an allocation's length is not stored", "    mem(g, \"store64\", 1, 0, WORD);\n", ""),
    ("an assignment's value runs before its target", "    gen_addr(g, n->a, 0);\n    slot = take_spill(g);\n    mem(g, \"store64\", temp(0), 14, slot);\n    gen_value_handled(g, n, t);\n    mem(g, \"load64\", temp(1), 14, slot);\n", "    gen_value_handled(g, n, t);\n    slot = take_spill(g);\n    gen_addr(g, n->a, 1);\n"),
    ("a narrow result is taken as fitting unproved", "        if (!fits) {\n            fit_signed(g, a, t);\n        }", "        if (0) {\n            fit_signed(g, a, t);\n        }"),
    ("a narrow load skips its translation unproved", "    if (!known) {\n        int done = new_label(g);\n        li(g, 12, lowest);", "    if (0) {\n        int done = new_label(g);\n        li(g, 12, lowest);"),
    ("a narrow store skips its translation unproved", "    if (known) {\n        mem(g, op, reg, base, off);\n        return;\n    }", "    if (1) {\n        mem(g, op, reg, base, off);\n        return;\n    }"),
    ("a ++ skips its checks unproved", "    load_typed(g, temp(1), temp(0), 0, t, n->proved);", "    load_typed(g, temp(1), temp(0), 0, t, 1);"),
    ("signed add does not check", 'op == \'+\' ? "cadd"', 'op == \'+\' ? "add"'),
    ("signed subtract does not check", 'op == \'-\' ? "csub"', 'op == \'-\' ? "sub"'),
    ("signed multiply does not check", ': "cmul", a, a, b', ': "mul", a, a, b'),
    ("narrow unsigned arithmetic does not wrap", "        wrap_unsigned(g, a, t);\n", ""),
    ("a load keeps a narrow reserved value", "        undefined_word(g, reg);\n        place(g, done);\n    }\n}\n\n/* store_typed", "        place(g, done);\n    }\n}\n\n/* store_typed"),
    ("a store loses Undefined", "        li(g, reg, lowest);\n", ""),
    ("dividing Undefined gives a number", "            branch(g, 13, ok);\n            jump(g, done);\n            place(g, ok);\n            op3(g, op == '/'", "            jump(g, ok);\n            jump(g, done);\n            place(g, ok);\n            op3(g, op == '/'"),
    ("signed compares as unsigned", 'is_float ? "flt" : is_signed_type(t) ? "slt" : "ltu"', 'is_float ? "flt" : "ltu"'),
    ("a float's <= is a flipped less-than", '    } else if (is_float) {\n', '    } else if (0) {\n'),
    ("and always runs its right side", "        branch(g, r, next);\n        jump(g, done);\n        place(g, next);\n        gen_expr(g, n->b, d, NULL);", "        place(g, next);\n        gen_expr(g, n->b, d, NULL);"),
    ("or always runs its right side", "        gen_expr(g, n->a, d, NULL);\n        branch(g, r, done);\n", "        gen_expr(g, n->a, d, NULL);\n"),
    ("a call loses the temporaries", "        mem(g, \"load64\", temp(i), 14, saved[i]);\n", ""),
    ("the second value is lost when temporaries run out", "    mem(g, \"load64\", temp(d), 14, slot);\n    g->spill_top = g->spill_top - 1;\n    return DEEP_REG;", "    g->spill_top = g->spill_top - 1;\n    return DEEP_REG;"),
    ("the stack is the largest frame, not the deepest chain", "    memo[fn] = g->frames[fn] + deepest;", "    memo[fn] = g->frames[fn] > deepest ? g->frames[fn] : deepest;"),
    ("calls are not noted", "        if (g->collecting) {\n            note_call(g, g->current_fn, (int)def->value);\n        }", ""),
    ("a struct by value is not copied", "            call_copy(g, temp(0), temp(1), size_of(g, p, p->type));\n", ""),
    ("break goes to continue", "    g->break_label = done;\n", "    g->break_label = next;\n"),
    ("a string runs off the end of memory", "state + HEAP_STATE + heap : at + g.strings_len + 4;", "state + HEAP_STATE + heap : at + g.strings_len;"),
    ("u64 too large becomes a signed number", "            op3(g, \"slt\", 13, r, 12);\n            li(g, 12, 1);\n            op3(g, \"xor\", 13, 13, 12);\n            branch(g, 13, fits);\n", "            jump(g, fits);\n"),
    ("large u64 goes to f64 as negative", "        if (from->kind == TY_U64) {\n            /* The top bit", "        if (0) {\n            /* The top bit"),
    ("a saturated f64 is a number", "            branch(g, 13, done);\n            place(g, bad);\n", "            jump(g, done);\n            place(g, bad);\n"),
    ("field offsets ignore alignment", "        off = (off + a - 1) / a * a;\n", ""),
    ("arguments past the registers are not read", "                mem(g, \"load64\", 6, 14, g->frame + (int64_t)(word + i - ARG_REGS) * WORD);\n", ""),
    ("in forgets its lower end", "    branch(g, r, next);\n    jump(g, done);\n    place(g, next);\n    gen_expr(g, n->c, d, t);", "    jump(g, next);\n    jump(g, done);\n    place(g, next);\n    gen_expr(g, n->c, d, t);"),
]


def main():
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    scratch = sys.argv[1] if len(sys.argv) > 1 else tempfile.mkdtemp(prefix="mf_mutation")
    work = os.path.join(scratch, "work")
    shutil.rmtree(work, ignore_errors=True)
    shutil.copytree(root, work, ignore=shutil.ignore_patterns(".git", "build"))
    env = dict(os.environ, NANOFAHR=os.path.abspath(os.environ.get("NANOFAHR", os.path.join(root, "..", "nanoFahr"))))
    if subprocess.run(["make", "test"], cwd=work, env=env, capture_output=True).returncode != 0:
        print("FAIL baseline: the tests must pass first")
        return 1
    survived = []
    for file, bugs in (("check.c", BUGS), ("gen.c", GEN_BUGS)):
        path = os.path.join(work, "src", file)
        with open(path) as f:
            source = f.read()
        for name, old, new in bugs:
            if source.count(old) != 1:
                print(f"FAIL {name}: its text appears {source.count(old)} times")
                return 1
            with open(path, "w") as f:
                f.write(source.replace(old, new))
            if subprocess.run(["make", "test"], cwd=work, env=env, capture_output=True).returncode == 0:
                survived.append(name)
        with open(path, "w") as f:
            f.write(source)
    if subprocess.run(["make", "test"], cwd=work, env=env, capture_output=True).returncode != 0:
        print("FAIL control: the restored copy does not pass")
        return 1
    print(f"{len(BUGS) + len(GEN_BUGS) - len(survived)} of {len(BUGS) + len(GEN_BUGS)} caught")
    if survived:
        print("FAIL survived:\n  " + "\n  ".join(survived))
        return 1
    print("PASS mutation")
    return 0


if __name__ == "__main__":
    sys.exit(main())
