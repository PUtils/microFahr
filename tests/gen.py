#!/usr/bin/env python3
"""Compiles programs to nanoFahr and runs them. Life has to match the version compiled by hand. Arithmetic and conversions at the edges of every type
have to match the model below, which is written from the reference and shares nothing with the generator. A missing nanoFahr is a failure, not a skip.

usage: gen.py mfc [mfc_asan]     NANOFAHR names nanoFahr's repository, by default ../nanoFahr
"""
import glob
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
NF = os.path.join(os.environ.get("NANOFAHR", os.path.join(ROOT, "..", "nanoFahr")), "build")
PASSED = 77

SIGNED = {"i8": 8, "i16": 16, "i32": 32, "i64": 64}
UNSIGNED = {"u8": 8, "u16": 16, "u32": 32, "u64": 64}


def most(t):
    return 2 ** (SIGNED[t] - 1) - 1


def fit(t, v):
    """A signed value: None is Undefined. The lowest value of each type is reserved for it."""
    if v is None or abs(v) > most(t):
        return None
    return v


def wrap(t, v):
    return v % 2 ** UNSIGNED[t]


def trunc_div(a, b):
    q = abs(a) // abs(b)
    return q if (a < 0) == (b < 0) else -q


def model(t, op, a, b):
    if t in UNSIGNED:
        if op == "+": return wrap(t, a + b)
        if op == "-": return wrap(t, a - b)
        if op == "*": return wrap(t, a * b)
        if op == "/": return a // b
        return a % b
    if a is None or b is None:
        return None
    if op == "+": return fit(t, a + b)
    if op == "-": return fit(t, a - b)
    if op == "*": return fit(t, a * b)
    if op == "/": return fit(t, trunc_div(a, b))
    return fit(t, a - b * trunc_div(a, b))


def lit(v):
    return "Undefined" if v is None else str(v)


def edges(t):
    if t in SIGNED:
        m = most(t)
        return [None, -m, -m + 1, -2, -1, 0, 1, 2, 7, m - 1, m]
    top = 2 ** UNSIGNED[t] - 1
    return [0, 1, 2, 7, top // 2, top // 2 + 1, top - 1, top]


def divisors(t):
    if t in SIGNED:
        return [-1, 2, -3, most(t), -most(t)]
    return [1, 2, 3, 2 ** UNSIGNED[t] - 1]


def expect(t, name, want, case):
    code = 1 + case % 200
    if want is None:
        return f"if (not ({name} is Undefined)) {{ ret {code}; }}"
    if t in SIGNED:
        return f"if ({name} is Undefined) {{ ret {code}; }} if ({name} != {lit(want)}) {{ ret {code}; }}"
    return f"if ({name} != {lit(want)}) {{ ret {code}; }}"


def float_lit(x):
    return "%.0f.0" % x if x == int(x) else repr(x)


def arithmetic_program():
    """Globals carry the operands, so nothing can be worked out in advance, and every load and store of each type is on the path."""
    out = ["global {"]
    for t in list(SIGNED) + list(UNSIGNED):
        # Unsigned operands are modulo, as the model wraps them. Plain unsigned arithmetic has to be proved not to wrap.
        mod = "modulo " if t in UNSIGNED else ""
        out.append(f"    {mod}{t} a_{t}; {mod}{t} b_{t};")
    out.append("}")
    case = 0
    names = []
    for t in list(SIGNED) + list(UNSIGNED):
        body = []
        for op in "+-*":
            for a in edges(t):
                for b in edges(t):
                    case += 1
                    body.append(f"{{ a_{t} = {lit(a)}; b_{t} = {lit(b)}; {t} r = a_{t} {op} b_{t}; {expect(t, 'r', model(t, op, a, b), case)} }}")
                    # Used straight away, with no store to cut it down to size, it still has to be right.
                    case += 1
                    if t in UNSIGNED:
                        body.append(f"{{ if ((a_{t} {op} b_{t}) != {lit(model(t, op, a, b))}) {{ ret {1 + case % 200}; }} }}")
                    elif model(t, op, a, b) is None:
                        body.append(f"{{ if (not ((a_{t} {op} b_{t}) is Undefined)) {{ ret {1 + case % 200}; }} }}")
        for op in "/%":
            for a in edges(t):
                for b in divisors(t):
                    case += 1
                    body.append(f"{{ a_{t} = {lit(a)}; {t} r = a_{t} {op} {b}; {expect(t, 'r', model(t, op, a, b), case)} }}")
        if t in SIGNED:
            for a in edges(t):
                case += 1
                want = None if a is None else -a
                body.append(f"{{ a_{t} = {lit(a)}; {t} r = -a_{t}; {expect(t, 'r', want, case)} }}")
        names.append(f"check_{t}")
        out.append(f"i64 check_{t}() {{\n" + "\n".join(body) + "\nret 0;\n}")
    calls = "\n".join(f"{{ i64 r = {n}() else {{ ret 250; }}; if (r != 0) {{ ret r; }} }}" for n in names)
    out.append(f"i64 main() {{\n{calls}\nret {PASSED};\n}}")
    return "\n".join(out), case


def compare_program():
    out = ["global {"]
    types = list(SIGNED) + list(UNSIGNED)
    for t in types:
        out.append(f"    {t} a_{t}; {t} b_{t};")
    out.append("}")
    body = []
    case = 0
    ops = {"<": lambda a, b: a < b, "<=": lambda a, b: a <= b, ">": lambda a, b: a > b, ">=": lambda a, b: a >= b,
           "==": lambda a, b: a == b, "!=": lambda a, b: a != b}
    for t in types:
        vals = [v for v in edges(t) if v is not None]
        for a in vals:
            for b in vals:
                for op, f in ops.items():
                    case += 1
                    code = 1 + case % 200
                    pa = f"{t} x = a_{t}; if (x is Undefined) {{ ret 251; }} {t} y = b_{t}; if (y is Undefined) {{ ret 251; }}" if t in SIGNED else f"{t} x = a_{t}; {t} y = b_{t};"
                    check = f"if (not r) {{ ret {code}; }}" if f(a, b) else f"if (r) {{ ret {code}; }}"
                    body.append(f"{{ a_{t} = {a}; b_{t} = {b}; {pa} bool r = x {op} y; {check} }}")
    out.append("i64 main() {\n" + "\n".join(body) + f"\nret {PASSED};\n}}")
    return "\n".join(out), case


def cast_model(frm, to, v):
    if to in UNSIGNED:
        return wrap(to, v)
    return fit(to, v)


def cast_program():
    types = list(SIGNED) + list(UNSIGNED)
    out = ["global {"]
    for t in types:
        out.append(f"    {t} a_{t};")
    out.append("}")
    body = []
    case = 0
    for frm in types:
        for to in types:
            for v in edges(frm):
                if v is None and to in UNSIGNED:
                    continue
                case += 1
                proof = f"if (x is Undefined) {{ ret 252; }}" if frm in SIGNED and to in UNSIGNED else ""
                body.append(f"{{ a_{frm} = {lit(v)}; {frm} x = a_{frm}; {proof} {to} r = x as {to}; {expect(to, 'r', cast_model(frm, to, v), case)} }}")
    out.append("i64 main() {\n" + "\n".join(body) + f"\nret {PASSED};\n}}")
    return "\n".join(out), case


def float_program():
    body = []
    case = 0
    ints = [0, 1, -1, 7, -7, 2 ** 31, -(2 ** 31), 2 ** 53 + 1, 2 ** 62 + 513, -(2 ** 62) - 513, 2 ** 63 - 1, -(2 ** 63) + 1]
    for v in ints:
        case += 1
        code = 1 + case % 200
        want = float(v)
        body.append(f"{{ gi = {v}; i64 x = gi; if (x is Undefined) {{ ret 252; }} f64 r = x as f64; if (r != {float_lit(want)}) {{ ret {code}; }} }}")
    for v in [0, 1, 2 ** 53 + 1, 2 ** 63, 2 ** 63 + 1025, 2 ** 63 + 1024, 2 ** 64 - 1, 2 ** 64 - 1025]:
        case += 1
        code = 1 + case % 200
        body.append(f"{{ gu = {v}; f64 r = gu as f64; if (r != {float_lit(float(v))}) {{ ret {code}; }} }}")
    for v, want in [(0.0, 0), (1.5, 1), (-1.5, -1), (1000000.0, 1000000), (9007199254740992.0, 2 ** 53), (9223372036854775808.0, None),
                    (-9223372036854775808.0, None), (100000000000000000000.0, None)]:
        case += 1
        code = 1 + case % 200
        body.append(f"{{ gf = {float_lit(v)}; i64 r = gf as i64; {expect('i64', 'r', want, case)} }}")
    for v, t, want in [(300.0, "i8", None), (100.0, "i8", 100), (40000.0, "i16", None), (3000000000.0, "i32", None), (300.0, "u8", 44), (70000.0, "u16", 4464)]:
        case += 1
        body.append(f"{{ gf = {float_lit(v)}; {t} r = gf as {t}; {expect(t, 'r', want, case)} }}")
    # NaN does not fit a signed type, compares false with everything, and != is true.
    body.append("{ gf = 0.0; f64 n = gf / gf; i64 r = n as i64; if (not (r is Undefined)) { ret 201; } if (n == n) { ret 202; } if (n < 1.0) { ret 203; } if (n <= 1.0) { ret 204; } if (n > 1.0) { ret 205; } if (n >= 1.0) { ret 206; } if (not (n != n)) { ret 207; } }")
    a, b = 1.5, 0.1
    for op, want in [("+", a + b), ("-", a - b), ("*", a * b), ("/", a / b)]:
        case += 1
        code = 1 + case % 200
        body.append(f"{{ gf = 1.5; gg = 0.1; f64 r = gf {op} gg; f64 w = gf {op} gg; if (r != w) {{ ret {code}; }} }}")
    body.append("{ gf = 2.5; f64 r = -gf; if (r != -2.5) { ret 208; } if (r + 2.5 != 0.0) { ret 209; } }")
    src = "global { i64 gi; u64 gu; f64 gf; f64 gg; }\ni64 main() {\n" + "\n".join(body) + f"\nret {PASSED};\n}}"
    return src, case


PRINT = "host void print(read u8[] text) = 1;\n"

# Each program, what it should exit with, and what it should print.
PROGRAMS = [
    ("the smallest", "i64 main() { ret 5; }", 5, ""),
    ("a string", PRINT + 'i64 main() { print("hello\\n"); ret 0; }', 0, "hello\n"),
    ("the same string twice", PRINT + 'i64 main() { print("ab"); print("ab"); print("b"); ret 0; }', 0, "ababb"),
    ("a string with every length mod 4", PRINT + 'i64 main() { print("a"); print("bc"); print("def"); print("ghij"); print("klmno"); ret 0; }', 0, "abcdefghijklmno"),
    ("a global's initial values", "global { i64 a = 3; u8 b = 200; i8 c = -5; bool d = true; u64 e = 88172645463325252; f64 f = 1.5; i32 g; }\n"
     "i64 main() { i64 a2 = a; if (a2 is Undefined) { ret 1; } if (a2 != 3) { ret 1; } if (b != 200) { ret 2; } i8 c2 = c; if (c2 is Undefined) { ret 3; } if (c2 != -5) { ret 3; } if (not d) { ret 4; }"
     " if (e != 88172645463325252) { ret 5; } if (f != 1.5) { ret 6; } i32 g2 = g; if (g2 is Undefined) { ret 7; } if (g2 != 0) { ret 7; } ret 42; }", 42, ""),
    ("a chain of calls", "i64 c(i64 n) { ret n * 2; }\ni64 b(i64 n) { i64 r = c(n) else { ret 0; }; ret r + 1; }\ni64 a(i64 n) { i64 r = b(n) else { ret 0; }; ret r * 3; }\n"
     "i64 main() { i64 r = a(5) else { ret 1; }; ret r; }", 33, ""),
    ("calls among temporaries", "i64 one() { ret 1; }\ni64 two() { ret one() + one(); }\ni64 main() { i64 r = two() * 10 + one() * two() + two() else { ret 1; }; ret r; }", 24, ""),
    ("arguments past the registers", "i64 f(i64 a, i64 b, i64 c, i64 d, i64 e, i64 f2, i64 g, i64 h) { ret a + b * 2 + c * 3 + d * 4 + e * 5 + f2 * 6 + g * 7 + h * 8; }\n"
     "i64 main() { i64 r = f(1, 2, 3, 4, 5, 6, 7, 8) else { ret 1; }; ret r; }", 204, ""),
    ("narrow arguments past the registers", "i64 f(i64 a, i64 b, i64 c, i64 d, i64 e, i8 g, u8 h) { if (g is Undefined) { ret 100; } ret g as i64 + h as i64; }\n"
     "i64 main() { i64 r = f(1, 2, 3, 4, 5, Undefined, 7) else { ret 1; }; ret r; }", 100, ""),
    ("edit on a scalar", "void bump(edit i64 x) { x = x + 1; }\ni64 main() { i64 a = 4; bump(a); bump(a); if (a is Undefined) { ret 1; } ret a; }", 6, ""),
    ("read and edit on a narrow scalar", "i64 get(read i8 x) { if (x is Undefined) { ret 9; } ret x as i64; }\nvoid set(edit i8 x) { x = Undefined; }\n"
     "i64 main() { i8 a = 4; i64 b = get(a) else { ret 1; }; set(a); i64 c = get(a) else { ret 2; }; ret b * 10 + c; }", 49, ""),
    ("a struct by value is a copy", "struct P { i64 x; u8 y; i32 z; }\nvoid f(P p) { p.x = 9; p.y = 9; }\n"
     "i64 main() { P p = 0; p.x = 1; p.y = 2; p.z = 3; f(p); i64 x = p.x; i32 z = p.z; if (x is Undefined) { ret 1; } if (z is Undefined) { ret 1; } ret x * 100 + p.y as i64 * 10 + z as i64; }", 123, ""),
    ("a struct by value can be read", "struct P { i64 x; u8 y; }\ni64 f(P p) { i64 x = p.x; if (x is Undefined) { ret 1; } ret x * 10 + p.y as i64; }\n"
     "i64 main() { P p = 0; p.x = 5; p.y = 6; i64 r = f(p) else { ret 2; }; ret r; }", 56, ""),
    ("an array by value can be read", "i64 f(u8[3] a) { ret a[2] as i64; }\ni64 main() { u8[3] a = 0; a[2] = 9; i64 r = f(a) else { ret 2; }; ret r; }", 9, ""),
    ("a struct's layout, as a host sees it", "struct Q { u8 a; i64 b; u16 c; }\nhost void dump(read Q q) = 1;\n"
     "i64 main() { Q q = 0; q.a = 65; q.b = 66; q.c = 67; dump(q); ret 0; }", 0, "A" + "\0" * 7 + "B" + "\0" * 7 + "C" + "\0" * 7),
    ("a struct by edit", "struct P { i64 x; u8 y; }\nvoid f(edit P p) { p.x = 9; p.y = 8; }\ni64 main() { P p = 0; f(p); i64 x = p.x; if (x is Undefined) { ret 1; } ret x * 10 + p.y as i64; }", 98, ""),
    ("a struct returned", "struct P { i64 x; i64 y; }\nP mk(i64 a, i64 b) { P p = 0; p.x = a; p.y = b; ret p; }\n"
     "i64 main() { P p = mk(3, 4); P q = mk(5, 6); i64 r = p.x * 10 + p.y + q.x * 1000 + q.y * 100 else { ret 1; }; ret r; }", 5634 % 256, ""),
    ("a struct returned among temporaries", "struct P { i64 x; }\nP mk(i64 a) { P p = 0; p.x = a; ret p; }\ni64 g(P p) { ret p.x; }\n"
     "i64 main() { i64 r = g(mk(1)) * 100 + g(mk(2)) * 10 + g(mk(3)) else { ret 1; }; ret r; }", 123, ""),
    ("a struct assigned", "struct P { i64 x; u16 y; }\nglobal { P g; }\ni64 main() { P a = 0; a.x = 7; a.y = 8; g = a; a.x = 0; P b = g; i64 x = b.x; if (x is Undefined) { ret 1; } ret x * 10 + b.y as i64; }", 78, ""),
    ("struct layout", "struct Q { u8 a; i64 b; u16 c; }\nstruct R { u8 a; Q q; u8 z; }\nglobal { R[2] rs; }\n"
     "i64 main() { rs[1].q.b = 5; rs[1].q.c = 6; rs[1].a = 7; rs[1].z = 8; rs[0].z = 9; i64 b = rs[1].q.b; if (b is Undefined) { ret 1; } ret b * 1000 + rs[1].q.c as i64 * 100 + rs[1].a as i64 * 10 + rs[1].z as i64 + rs[0].z as i64; }", 5687 % 256, ""),
    ("an array cleared", "i64 main() { u8[32] a = 0; a[31] = 1; a = 0; ret a[31] as i64 + 3; }", 3, ""),
    ("arrays by read, and their length", "i64 sum(read u8[] a) { i64 s = 0; for (i64 i = 0; i < a.len; i++) { s = s + a[i] as i64; } ret s; }\n"
     "i64 main() { u8[3] a = 0; a[0] = 1; a[1] = 2; a[2] = 3; i64 r = sum(a) else { ret 1; }; ret r; }", 6, ""),
    ("an unsized array past the registers",
     "i64 f(i64 a, i64 b, i64 c, i64 d, read u8[] x) { i64 k = 1; if (k in 0..x.len) { ret x.len * 10 + x[k] as i64; } ret 0; }\n"
     "i64 main() { u8[3] a = 0; a[1] = 4; i64 r = f(0, 0, 0, 0, a) else { ret 1; }; ret r; }", 34, ""),
    ("an array of wide elements", "global { i32[5] a; }\ni64 main() { for (i64 i = 0; i < 5; i++) { a[i] = (i * 3) as i32; } i32 v = a[4]; if (v is Undefined) { ret 1; } ret v as i64; }", 12, ""),
    ("two dimensions", "global { u8[3][5] a; }\ni64 main() { a[2][4] = 7; a[1][4] = 2; a[2][3] = 1; ret a[2][4] as i64 * 10 + a[1][4] as i64 + a[2][3] as i64; }", 73, ""),
    ("the right side of and only runs if needed", PRINT + 'bool t(read u8[] s) { print(s); ret true; }\nbool u(read u8[] s) { print(s); ret false; }\n'
     'i64 main() { if (u("a") and t("b")) { ret 1; } if (t("c") and u("d")) { ret 1; } if (t("e") or u("f")) { } else { ret 1; } if (u("g") or t("h")) { } else { ret 1; } ret 0; }', 0, "acdegh"),
    ("not", "i64 main() { bool a = true; bool b = not a; if (b) { ret 1; } if (!b) { ret 2; } ret 3; }", 2, ""),
    ("break and continue", "i64 main() { i64 s = 0; for (i64 i = 0; i < 10; i++) { if (i == 2) { continue; } if (i == 5) { break; } s = s * 10 + i; } ret s; }", 134, ""),
    ("nested loops, and a while", "i64 main() { i64 s = 0; i64 k = 0; while (true) { if (k is Undefined) { ret 1; } if (k >= 3) { break; } for (i64 i = 0; i < 4; i++) { if (i == 2) { break; } s = s + 1; } k = k + 1; } ret s; }", 6, ""),
    ("counting down", "i64 main() { i64 s = 0; for (i64 i = 3; i >= 1; i--) { s = s * 10 + i; } ret s; }", 321 % 256, ""),
    ("++ and -- at every width", "global { i8 a = 126; modulo u8 b = 255; modulo u16 c; i64 d; }\ni64 main() { a++; b++; c--; d--; a++; i8 x = a; if (not (x is Undefined)) { ret 1; } if (b != 0) { ret 2; } if (c != 65535) { ret 3; } i64 e = d; if (e is Undefined) { ret 4; } if (e != -1) { ret 4; } ret 9; }", 9, ""),
    ("in", "i64 t(i64 v) { if (v is Undefined) { ret 0; } if (v in 2..5) { ret 1; } ret 0; }\ni64 main() { i64 a = t(1) + t(2) * 2 + t(4) * 4 + t(5) * 8 else { ret 99; }; ret a; }", 6, ""),
    ("in on unsigned", "global { u8 g = 200; }\ni64 main() { u8 v = g; if (v in 1..201) { ret 1; } ret 0; }", 1, ""),
    ("else takes Undefined", "i64 main() { i64 a = Undefined; i64 b = a else { ret 8; }; ret b; }", 8, ""),
    ("assign with else", "global { i64 g; }\ni64 main() { i64 a = 0; g = Undefined; a = g else { ret 8; }; ret a; }", 8, ""),
    ("skip", "i64 f() { i64 a = Undefined; i64 b = a skip; ret 1; }\ni64 main() { i64 r = f(); if (r is Undefined) { ret 8; } ret 9; }", 8, ""),
    ("skip leaves nothing behind", "i64 f(i64 x) { i64 b = x skip; ret b + 1; }\ni64 main() { i64 r = f(1) else { ret 1; }; i64 s = f(Undefined); if (s is Undefined) { ret r + 4; } ret 2; }", 6, ""),
    ("pointers", "struct P { i64 x; }\nglobal { i64 g; P s; u8[4] a; }\nvoid f(i64 *p) { if (p is Undefined) { ret; } *p = 3; }\n"
     "i64 main() { i64 *p = &g; f(p); i64 ptr q = adr g; i64 v = ptr q; P *r = &s; r.x = 4; P *r2 = &s; (*r2).x = (*r2).x + 1; u8 *b = &a[2]; *b = 6; i64 w = s.x; if (v is Undefined) { ret 1; } if (w is Undefined) { ret 1; } ret v * 100 + w * 10 + a[2] as i64; }", 356 % 256, ""),
    ("a pointer that is Undefined", "i64 main() { i64 *p = Undefined; if (p is Undefined) { ret 4; } ret 5; }", 4, ""),
    ("a global index keeps its proof through a call in the value", "global { i64 gi = 2; u8[4] a; }\nu8 f() { gi = 100; ret 9; }\n"
     "i64 main() { if (gi is Undefined) { ret 1; } if (gi in 0..4) { a[gi] = f(); } ret a[2] as i64; }", 9, ""),
    ("narrow values proved to fit", "i64 main() { i8 s = 0; for (i8 i = 0; i < 10; i++) { i8 d = i * 2 - 3; s = d; } if (s is Undefined) { ret 9; } i16 w = 300; i16 v = w * 100; i32 u = 70000; i32 q = u - 140000; "
     "if (s != 15) { ret 1; } if (v != 30000) { ret 2; } if (q != -70000) { ret 3; } i8 m = -127; i8 n = m + 0; if (n != -127) { ret 4; } ret 7; }", 7, ""),
    ("narrow values stored and loaded once proved", "global { i8[4] a; i16 g; }\ni64 main() { for (i64 i = 0; i < 4; i++) { i8 v = -100; a[i] = v; } i16 h = 32767; g = h; "
     "i8 x = a[3]; if (x is Undefined) { ret 1; } if (x != -100) { ret 2; } i16 y = g; if (y is Undefined) { ret 3; } if (y != 32767) { ret 4; } ret 7; }", 7, ""),
    ("range types across calls", "global { u8[10] t; }\ni64 in 0..10 bucket(i64 v) { if (v is Undefined) { ret 0; } if (v in 0..10) { ret v; } ret 9; }\n"
     "u8 at(i64 in 0..10 i) { ret t[i]; }\ni64 div(i64 a, i64 in 1..100 d) { ret a / d; }\n"
     "i64 main() { i64 in 0..10 k = bucket(42); t[k] = 7; i64 in 0..10 j = bucket(4); t[j] = 3; ret at(k) as i64 * 10 + at(j) as i64 + div(100, 50); }", 75, ""),
    ("narrow range arrays keep their values", "global { i8 in -100..101 [8] a; i16 in -30000..30001 [4] b; i32 in -5..6 [3] c; }\n"
     "i64 main() { for (i64 i = 0; i < 8; i++) { a[i] = -100; } a[7] = 100; b[0] = -30000; b[3] = 30000; c[1] = -5; "
     "i8 x = a[0]; i8 y = a[7]; i16 z = b[0]; i16 w = b[3]; i32 v = c[1]; i32 u = c[2]; "
     "if (x != -100) { ret 1; } if (y != 100) { ret 2; } if (z != -30000) { ret 3; } if (w != 30000) { ret 4; } if (v != -5) { ret 5; } if (u != 0) { ret 6; } "
     "i8 d = x + 27; if (d != -73) { ret 7; } ret 9; }", 9, ""),
    ("range fields, pointers and borrows", "struct P { i8 in -50..51 x; i64 y; }\nglobal { P p; i8 in 0..100 g = 7; }\n"
     "void bump(edit i8 in 0..100 v) { if (v < 99) { v++; } }\ni64 sum(read i8 in -50..51 [] a) { i64 t = 0; for (i64 i = 0; i < a.len; i++) { t = t + a[i] as i64; } ret t; }\n"
     "i64 main() { p.x = -50; i8 in 0..100 *q = &g; *q = 40; bump(g); i8 in -50..51 [3] a = 0; a[0] = 20; a[2] = -3; "
     "i8 h = g; i64 s = sum(a) else { ret 1; }; if (s != 17) { ret 2; } ret (p.x as i64 + 50) + h as i64 * 2; }", 82, ""),
    ("a narrow Undefined stays Undefined through ++ and --", "global { i8 g; }\ni64 main() { i8 a = 100; i8 b = 100; i8 x = a + b; x++; i64 r = 0; if (x is Undefined) { r = r + 1; } "
     "g = a + b; g--; if (g is Undefined) { r = r + 2; } i16 c = 30000; i16 y = c + c; y--; if (y is Undefined) { r = r + 4; } ret r; }", 7, ""),
    ("a local's slot used again", "i64 main() { i64 s = 0; { i64 a = 5; s = a; } { i64 b = 2; s = s * 10 + b; } ret s; }", 52, ""),
    ("names with a dash", "i64 a-b(i64 c-d) { ret c-d + 1; }\ni64 main() { i64 r = a-b(2) else { ret 9; }; ret r; }", 3, ""),
    ("unsigned as 64 bits, with large constants", "global { modulo u64 s = 88172645463325252; }\ni64 main() { s = s * 6364136223846793005 + 1442695040888963407; u64 t = s / 72057594037927936; i64 r = t as i64 else { ret 1; }; ret r; }", 189, ""),
    ("a literal adopts a float", "global { f64 f = 1.5; }\ni64 main() { f64 g = f + 1; if (g != 2.5) { ret 1; } if (2 < g) { ret 7; } ret 3; }", 7, ""),
    ("a function ending with no ret", "global { i64 g; }\nvoid f() { g = 6; }\ni64 main() { f(); i64 v = g; if (v is Undefined) { ret 1; } ret v; }", 6, ""),
    ("casts of literals", "i64 main() { u8 a = 300 as u8; i8 b = 300 as i8; u8 c = -1 as u8; if (a != 44) { ret 1; } if (not (b is Undefined)) { ret 2; } if (c != 255) { ret 3; } ret 4; }", 4, ""),
    ("labels", "@N (4)\n@TWICE (N * 2)\nglobal { u8[TWICE] a; }\ni64 main() { a[TWICE - 1] = N; ret a[7] as i64 + TWICE; }", 12, ""),
]


ALLOC_PROGRAMS = [
    ("length, and writing all of it", "i64 main() { u8[] *b = alloc<u8>(40) else { ret 1; }; for (i64 i = 0; i < b.len; i++) { b[i] = 2; } i64 s = 0; for (i64 i = 0; i < b.len; i++) { s = s + b[i] as i64; } if (s is Undefined) { ret 2; } ret s; }", 80, ()),
    ("wide elements", "i64 main() { i64[] *b = alloc<i64>(5) else { ret 1; }; for (i64 i = 0; i < b.len; i++) { b[i] = i * 3; } i64 v = 0; for (i64 i = 0; i < b.len; i++) { v = b[i]; } if (v is Undefined) { ret 2; } ret v; }", 12, ()),
    ("struct elements", "struct P { u8 a; i64 b; }\ni64 main() { P[] *s = alloc<P>(3) else { ret 1; }; for (i64 i = 0; i < s.len; i++) { s[i].a = 9; s[i].b = i; } i64 r = 0; for (i64 i = 0; i < s.len; i++) { r = r + s[i].b + s[i].a as i64; } if (r is Undefined) { ret 2; } ret r; }", 30, ()),
    ("starts cleared", "i64 main() { u8[] *b = alloc<u8>(64) else { ret 1; }; i64 s = 0; for (i64 i = 0; i < b.len; i++) { s = s + b[i] as i64; } if (s is Undefined) { ret 2; } ret s + 5; }", 5, ()),
    ("cleared when used again", "i64 main() { u8[] *a = alloc<u8>(64) else { ret 1; }; for (i64 i = 0; i < a.len; i++) { a[i] = 7; } free(a); u8[] *b = alloc<u8>(64) else { ret 2; }; i64 s = 0; for (i64 i = 0; i < b.len; i++) { s = s + b[i] as i64; } if (s is Undefined) { ret 3; } ret s + 5; }", 5, ()),
    ("a copy of a freed pointer is dead", "i64 main() { u8[] *p = alloc<u8>(16) else { ret 1; }; u8[] *q = p; if (q is Undefined) { ret 2; } free(p); if (q is Undefined) { ret 7; } ret 3; }", 7, ()),
    ("still dead when the block is used again", "i64 main() { u8[] *p = alloc<u8>(16) else { ret 1; }; u8[] *q = p; free(p); u8[] *n = alloc<u8>(16) else { ret 2; }; if (not (q is Undefined)) { ret 3; } if (n is Undefined) { ret 4; } ret 7; }", 7, ()),
    ("else refuses a dead pointer", "i64 main() { u8[] *p = alloc<u8>(16) else { ret 1; }; u8[] *q = p; free(p); u8[] *r = q else { ret 7; }; ret r.len; }", 7, ()),
    ("skip refuses a dead pointer", "u8[] *f(u8[] *q) { u8[] *r = q skip; ret r; }\ni64 main() { u8[] *p = alloc<u8>(16) else { ret 1; }; u8[] *q = p; free(p); u8[] *s = f(q); if (s is Undefined) { ret 7; } ret 2; }", 7, ()),
    ("a cleared pointer is Undefined", "struct N { i64 *p; }\nglobal { i64 *g; }\ni64 main() { i64 *q = g; if (not (q is Undefined)) { ret 1; } N n = 0; i64 *r = n.p; if (r is Undefined) { ret 7; } ret 2; }", 7, ()),
    ("a pointer to a global stays alive", "global { i64 g; }\ni64 f() { ret 1; }\ni64 main() { i64 *p = &g; i64 a = f() else { ret 1; }; if (p is Undefined) { ret 2; } *p = 7; i64 v = g; if (v is Undefined) { ret 3; } ret v; }", 7, ()),
    ("a pointer passed along and printed", PRINT + "void show(u8[] *p) { if (p is Undefined) { ret; } print(*p); }\ni64 main() { u8[] *b = alloc<u8>(3) else { ret 1; }; for (i64 i = 0; i < b.len; i++) { b[i] = 65; } show(b); ret 4; }", 4, ()),
    ("a pointer kept in a struct, and edited", "struct H { u8[] *p; }\nvoid swap(edit u8[] *x) { u8[] *n = alloc<u8>(9) else { ret; }; if (x is Undefined) { ret; } free(x); x = n; }\ni64 main() { u8[] *b = alloc<u8>(3) else { ret 1; }; swap(b); H h = 0; h.p = b; u8[] *c = h.p; if (c is Undefined) { ret 2; } ret c.len; }", 9, ()),
    ("no room gives Undefined", "i64 main() { u8[] *b = alloc<u8>(100000) else { ret 9; }; ret 1; }", 9, ("--heap", "4096")),
    ("the heap running out gives Undefined", "i64 main() { for (i64 i = 0; i < 1000; i++) { u8[] *b = alloc<u8>(100) else { ret 9; }; } ret 1; }", 9, ("--heap", "4096")),
    ("exactly the heap", "i64 main() { u8[] *b = alloc<u8>(4080) else { ret 1; }; u8[] *c = alloc<u8>(1) else { ret 9; }; ret 2; }", 9, ("--heap", "4096")),
    ("a negative count gives Undefined", "global { i64 n = -1; }\ni64 main() { i64 c = n; if (c is Undefined) { ret 1; } u8[] *b = alloc<u8>(c) else { ret 9; }; ret 2; }", 9, ()),
    ("a count that overflows gives Undefined", "global { i64 n = 4611686018427387904; }\ni64 main() { i64 c = n; if (c is Undefined) { ret 1; } i64[] *b = alloc<i64>(c) else { ret 9; }; ret 2; }", 9, ()),
    ("a count of zero", "i64 main() { u8[] *b = alloc<u8>(0) else { ret 1; }; i64 n = b.len; free(b); ret n + 3; }", 3, ()),
    ("freeing gives the room back", "i64 main() { for (i64 i = 0; i < 20000; i++) { u8[] *b = alloc<u8>(1000) else { ret 9; }; free(b); } ret 3; }", 3, ("--heap", "65536")),
    ("a generation never wraps round", "i64 main() { u8[] *first = alloc<u8>(16) else { ret 1; }; u8[] *keep = first; free(first); for (i64 i = 0; i < 70000; i++) { u8[] *b = alloc<u8>(16) else { ret 9; }; free(b); if (not (keep is Undefined)) { ret 7; } } ret 3; }", 3, ()),
    ("every size at once", """struct Slot { u8[] *p; u8 tag; }
global { Slot[16] slots; modulo u64 seed = 12345; }
u64 rnd() { seed = seed * 6364136223846793005 + 1442695040888963407; ret seed / 4294967296; }
i64 main() {
    for (i64 k = 0; k < 4000; k++) {
        u64 r = rnd();
        i64 s = (r % 16) as i64 else { ret 1; };
        u64 r2 = rnd();
        i64 n = (r2 % 3000) as i64 else { ret 1; };
        if (s in 0..16) {
            u8[] *cur = slots[s].p;
            if (cur is Undefined) {
                u8[] *b = alloc<u8>(n) else { ret 2; };
                u8 tag = (k % 250 + 1) as u8;
                for (i64 i = 0; i < b.len; i++) {
                    if (b[i] != 0) { ret 3; }
                    b[i] = tag;
                }
                slots[s].p = b;
                slots[s].tag = tag;
            } else {
                u8 tag = slots[s].tag;
                for (i64 i = 0; i < cur.len; i++) {
                    if (cur[i] != tag) { ret 4; }
                }
                free(cur);
                slots[s].p = Undefined;
            }
        }
    }
    ret 77;
}
""", 77, ("--heap", "1048576")),
]


def multi_file(mfc, tmp):
    """Files named together share one namespace and one set of labels, and nothing can start in one and finish in the next."""
    bad = []
    a = os.path.join(tmp, "m_a.fahr")
    b = os.path.join(tmp, "m_b.fahr")
    asm = os.path.join(tmp, "m.nfahr")

    def build(text_a, text_b):
        with open(a, "w") as f:
            f.write(text_a)
        with open(b, "w") as f:
            f.write(text_b)
        return run([mfc, a, b, "-S", "-o", asm], text=True, errors="replace")

    done = build("@N (4)\nstruct P { i64 x; }\nglobal { i64 g = 3; }\ni64 twice(i64 v) { ret v * 2 + later(); }\ni64 later2() { ret 0; }\n",
                 "i64 later() { ret N; }\ni64 main() { P p = 0; p.x = g; i64 r = twice(p.x) else { ret 1; }; ret r; }\n")
    if done.returncode != 0:
        bad.append(f"two files: {done.stderr[:200]}")
    else:
        nfb = asm + ".nfb"
        run([os.path.join(NF, "nfas"), asm, "-o", nfb], check=True)
        got = run([os.path.join(NF, "nfrun"), nfb]).returncode
        if got != 10:
            bad.append(f"two files: exit {got}, wanted 10")
    for name, text_a, text_b, want, in_file in [
        ("the same name twice", "i64 f() { ret 1; }\n", "i64 f() { ret 2; }\ni64 main() { ret 0; }\n", "already taken", "m_b"),
        ("two global blocks", "global { i64 a; }\n", "global { i64 b; }\ni64 main() { ret 0; }\n", "global", "m_b"),
        ("a block running on into the next file", "void f() {\n", "}\ni64 main() { ret 0; }\n", "", "m_a"),
        ("a label already used in an earlier file", "i64 x() { ret 0; }\n", "@x (1)\ni64 main() { ret 0; }\n", "already used above", "m_b"),
        ("an error in the second file names it", "i64 f() { ret 1; }\n", "i64 main() { ret nothing; }\n", "does not exist", "m_b"),
    ]:
        done = build(text_a, text_b)
        if done.returncode != 1 or want not in done.stderr or in_file not in done.stderr:
            bad.append(f"{name}: exit {done.returncode}: {done.stderr[:200]}")
    return bad


def executables(mfc, tmp):
    """One command gives a program that runs by itself, with nanoFahr's own tools nowhere on the path."""
    bad = []
    life = os.path.join(ROOT, "examples", "life.fahr")
    exe = os.path.join(tmp, "life")
    done = run([mfc, life, "-o", exe], text=True, errors="replace")
    if done.returncode != 0:
        return [f"building life: {done.stderr[:200]}"]
    hand = os.path.join(tmp, "hand.nfb")
    run([os.path.join(NF, "nfas"), os.path.join(ROOT, "examples", "life.nfahr"), "-o", hand], check=True)
    want = run([os.path.join(NF, "nfrun"), "--allow", "1", hand])
    got = run([exe], env={}, cwd=tmp)
    if got.returncode != 5 or got.stdout != want.stdout:
        bad.append(f"life as a program: exit {got.returncode}: {got.stderr[:200]!r}")
    if sorted(f for f in os.listdir(tmp) if f.startswith("life")) != ["life"]:
        bad.append(f"building leaves files behind: {sorted(os.listdir(tmp))}")
    # The default name, as with gcc.
    work = os.path.join(tmp, "default")
    os.makedirs(work, exist_ok=True)
    done = run([os.path.abspath(mfc), life], cwd=work, text=True, errors="replace")
    if done.returncode != 0 or run([os.path.join(work, "a.out")]).returncode != 5:
        bad.append(f"the default output: {done.stderr[:200]}")
    # Moved elsewhere, and started through a relative path.
    moved = os.path.join(work, "moved")
    os.rename(exe, moved)
    if run(["./moved"], cwd=work).returncode != 5:
        bad.append("a moved program does not run")
    # Stopping at each step.
    nfb = os.path.join(work, "x.nfb")
    if run([mfc, life, "--nfb", "-o", nfb]).returncode != 0 or run([os.path.join(NF, "nfrun"), "--allow", "1", nfb]).returncode != 5:
        bad.append("--nfb does not give a working file")
    src = os.path.join(work, "t.fahr")

    def build(text, out):
        with open(src, "w") as f:
            f.write(text)
        return run([mfc, src, "-o", out], text=True, errors="replace")

    # A capability the host does not offer is found when building, and leaves nothing to run.
    out = os.path.join(work, "cap")
    done = build("host void show(read u8[] t) = 7;\ni64 main() { show(\"a\"); ret 0; }\n", out)
    if done.returncode != 1 or "do not offer" not in done.stderr or os.path.exists(out):
        bad.append(f"a capability nothing offers: exit {done.returncode}: {done.stderr[:200]}")
    # Declaring one without using it asks for nothing.
    out = os.path.join(work, "unused")
    done = build("host void show(read u8[] t) = 7;\ni64 main() { ret 6; }\n", out)
    if done.returncode != 0 or run([out]).returncode != 6:
        bad.append(f"a capability declared and not used: {done.stderr[:200]}")
    # Asking for a window gets the runner that has one, and only then. It says no to a frame or an event before a window is open, with no display needed.
    out = os.path.join(work, "win")
    done = build("struct Event { i64 kind; i64 key; i64 x; i64 y; }\nhost i64 window_open(i64 w, i64 h) = 3;\nhost void window_show(read u8[] rgba) = 4;\nhost i64 poll_event(edit Event e) = 5;\n"
                 "global { u8[16] frame; }\ni64 main() { window_show(frame); Event e = 0; i64 got = poll_event(e) else { ret 1; }; if (got != -1) { ret 2; } ret 7; }\n", out)
    if done.returncode != 0:
        bad.append(f"a window program: {done.stderr[:200]}")
    else:
        got = run([out])
        if got.returncode != 7:
            bad.append(f"a window program with no window: exit {got.returncode}: {got.stderr[:200]!r}")
        if os.path.getsize(out) < 300000:
            bad.append("a program asking for a window did not get the window runner")
    if os.path.getsize(os.path.join(work, "a.out")) > 100000:
        bad.append("a text program carries the window runner")
    fire = os.path.join(work, "fire")
    done = run([mfc, os.path.join(ROOT, "examples", "fire.fahr"), "-o", fire], text=True, errors="replace")
    if done.returncode != 0:
        bad.append(f"the fire does not build: {done.stderr[:200]}")
    # The manual has to cover every option the compiler takes, and every capability it offers.
    with open(os.path.join(ROOT, "src", "main.c")) as f:
        options = set(re.findall(r'strcmp\(argv\[i\], "(-[-\w]*)"\)', f.read()))
    with open(os.path.join(ROOT, "man", "mfc.1")) as f:
        manual = f.read().replace("\\-", "-")
    for option in sorted(options):
        if option not in manual:
            bad.append(f"the manual does not mention {option}")
    if len(options) < 6:
        bad.append(f"found too few options to check the manual against: {options}")
    for name in ("print", "scan", "window_open", "window_show", "poll_event"):
        if name not in manual:
            bad.append(f"the manual does not mention {name}")
    # A file that is not there says so.
    done = run([mfc, os.path.join(work, "no_such_file.fahr"), "-o", os.path.join(work, "none")], text=True, errors="replace")
    if done.returncode != 1 or "No such file" not in done.stderr:
        bad.append(f"a missing source file: exit {done.returncode}: {done.stderr[:200]}")
    # A compile error leaves nothing behind.
    out = os.path.join(work, "broken")
    done = build("i64 main() { ret nothing; }\n", out)
    if done.returncode != 1 or os.path.exists(out) or os.path.exists(out + ".nfahr"):
        bad.append("a compile error leaves a file behind")
    # A trap says so, and the sandbox is still there. A checked program has no way left to trap, so the bytecode is written by hand, and put
    # behind the same runner.
    trap_asm = os.path.join(work, "trap.nfahr")
    with open(trap_asm, "w") as f:
        f.write(".mem 64\n.code\nli r1, 100000\nload8 r2, r1, 0\nhalt r2\n")
    trap_nfb = os.path.join(work, "trap.nfb")
    run([os.path.join(NF, "nfas"), trap_asm, "-o", trap_nfb], check=True)
    runner = open(os.path.join(work, "a.out"), "rb").read()
    life_len = int.from_bytes(runner[-16:-8], "little")
    runner = runner[:-16 - life_len]
    code_bytes = open(trap_nfb, "rb").read()
    out = os.path.join(work, "trap")
    with open(out, "wb") as f:
        f.write(runner + code_bytes + len(code_bytes).to_bytes(8, "little") + b"MFAHRBIN")
    os.chmod(out, 0o755)
    done = run([out])
    if done.returncode != 126 or b"memory" not in done.stderr:
        bad.append(f"a trap in a program: exit {done.returncode}: {done.stderr[:200]!r}")
    # A program that runs for longer than nfrun's default limit is simply allowed to.
    out = os.path.join(work, "long")
    if build("i64 main() { i64 s = 0; for (i64 i = 0; i < 300000000; i++) { s = i; } ret 8; }\n", out).returncode != 0 or run([out]).returncode != 8:
        bad.append("a long program did not finish")
    # A runner with no program, and a damaged one, are refused.
    data = open(os.path.join(work, "a.out"), "rb").read()
    tail = os.path.join(work, "cut")
    with open(tail, "wb") as f:
        f.write(data[:-1])
    os.chmod(tail, 0o755)
    if run([tail]).returncode != 125:
        bad.append("a program with its end cut off is not refused")
    # A new file, as macOS kills an executable that was changed in place after it last ran.
    tail = os.path.join(work, "huge")
    with open(tail, "wb") as f:
        f.write(data[:-16] + (2 ** 60).to_bytes(8, "little") + data[-8:])
    os.chmod(tail, 0o755)
    if run([tail]).returncode != 125:
        bad.append("a program claiming a huge length is not refused")
    # The output cannot be a source file.
    with open(src, "w") as f:
        f.write("i64 main() { ret 0; }\n")
    if run([mfc, src, "-o", src]).returncode != 2 or "main" not in open(src).read():
        bad.append("the output can overwrite the source")
    return bad


def deep(n):
    """So many nested operations that the temporaries run out, with calls among them, which have to keep what the others hold."""
    expr = "one()"
    for i in range(n):
        expr = f"(one() + {expr} * 2 - g)" if i % 3 else f"(g + (one() + {expr}))"
    return "global { i64 g = 1; }\ni64 one() { ret 1; }\n" + f"i64 main() {{ i64 r = {expr} else {{ ret 1; }}; ret r; }}"


def deep_value(n):
    v = 1
    for i in range(n):
        v = (1 + v * 2 - 1) if i % 3 else (1 + (1 + v))
    return v


def run(cmd, **kw):
    return subprocess.run(cmd, capture_output=True, **kw)


def compile_and_run(mfc, src, tmp, allow=("--allow", "1"), extra=()):
    fahr = os.path.join(tmp, "t.fahr")
    asm = os.path.join(tmp, "t.nfahr")
    nfb = os.path.join(tmp, "t.nfb")
    with open(fahr, "w", encoding="utf8") as f:
        f.write(src)
    args = [mfc, fahr, "-S", "-o", asm] + list(extra)
    done = run(args, text=True, errors="replace")
    if done.returncode != 0:
        return None, f"mfc exited {done.returncode}: {done.stderr.strip()[-300:]}", b""
    done = run([os.path.join(NF, "nfas"), asm, "-o", nfb], text=True, errors="replace")
    if done.returncode != 0:
        return None, f"nfas exited {done.returncode}: {done.stderr.strip()[-300:]}", b""
    done = run([os.path.join(NF, "nfrun"), *allow, nfb])
    return done.returncode, done.stderr.decode("utf8", "replace"), done.stdout


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    if not os.path.exists(os.path.join(NF, "nfas")) or not os.path.exists(os.path.join(NF, "nfrun")):
        print(f"FAIL gen: no nfas and nfrun in {NF}: build nanoFahr, or set NANOFAHR")
        return 1
    bad = []
    counts = {}
    with tempfile.TemporaryDirectory() as tmp:
        for mfc in sys.argv[1:]:
            code, err, out = compile_and_run(mfc, open(os.path.join(ROOT, "examples", "life.fahr"), encoding="utf8").read(), tmp)
            hand = os.path.join(tmp, "hand.nfb")
            run([os.path.join(NF, "nfas"), os.path.join(ROOT, "examples", "life.nfahr"), "-o", hand], check=True)
            want = run([os.path.join(NF, "nfrun"), "--allow", "1", hand])
            if code != want.returncode or out != want.stdout or code != 5:
                bad.append(f"life: exit {code} {err[:200]}, and by hand {want.returncode}, or its output differs")
            for name, src, exit_code, stdout in PROGRAMS:
                code, err, out = compile_and_run(mfc, src, tmp)
                if code is None:
                    bad.append(f"{name}: {err}")
                elif exit_code is not None and (code != exit_code or out.decode("utf8", "replace") != stdout):
                    bad.append(f"{name}: exit {code}, wanted {exit_code}: {out[:80]!r} {err[:200]}")
            for src_fn in (arithmetic_program, compare_program, cast_program, float_program):
                src, cases = src_fn()
                counts[src_fn.__name__] = cases
                code, err, out = compile_and_run(mfc, src, tmp)
                if code != PASSED:
                    bad.append(f"{src_fn.__name__}: exit {code}, wanted {PASSED}, so a case differs from the model: {err[:300]}")
            for n in (3, 6, 12, 40):
                code, err, out = compile_and_run(mfc, deep(n), tmp)
                if code != deep_value(n) % 256 and deep_value(n) < 2 ** 62:
                    bad.append(f"depth {n}: exit {code}, wanted {deep_value(n) % 256}: {err[:200]}")
            # The stack is sized to the deepest chain of calls, so large frames, one inside another, still fit, and the globals above stay intact.
            chain = ("global { i64 g = 5; }\n"
                     "i64 c() { u8[30000] z = 0; z[29999] = 3; ret z[29999] as i64; }\n"
                     "i64 b() { u8[50000] y = 0; y[0] = 2; i64 r = c() else { ret 0; }; ret r + y[0] as i64; }\n"
                     "i64 a() { u8[70000] x = 0; x[69999] = 1; i64 r = b() else { ret 0; }; ret r + x[69999] as i64; }\n"
                     "i64 main() { i64 r = a() else { ret 1; }; i64 h = g; if (h is Undefined) { ret 2; } ret r * 10 + h; }")
            code, err, out = compile_and_run(mfc, chain, tmp)
            if code != 65:
                bad.append(f"large frames inside each other: exit {code}, wanted 65: {err[:200]}")
            fahr = os.path.join(tmp, "stack.fahr")
            with open(fahr, "w") as f:
                f.write(chain)
            done = run([mfc, fahr, "-S", "-o", os.path.join(tmp, "stack.nfahr")], text=True)
            asm_text = open(os.path.join(tmp, "stack.nfahr")).read()
            sizes = re.search(r"li r14, (\d+)", asm_text)
            if sizes is None or not 150000 <= int(sizes.group(1)) <= 151000:
                bad.append(f"the stack for frames of 70, 50 and 30 thousand bytes is {sizes.group(1) if sizes else None}, not their sum and a little")
            for name, src, want, args in ALLOC_PROGRAMS:
                code, err, out = compile_and_run(mfc, src, tmp, extra=args)
                if code != want:
                    bad.append(f"{name}: exit {code}, wanted {want}: {err[:220]}")
            bad.extend(multi_file(mfc, tmp))
            bad.extend(executables(mfc, tmp))
            # Every example in the reference has to reach the assembler.
            examples = 0
            for page in sorted(glob.glob(os.path.join(ROOT, "docs", "reference", "*.md"))):
                with open(page, encoding="utf8") as f:
                    text = f.read()
                for code_text in re.findall(r"```fahr\n(.*?)```", text, re.S):
                    examples += 1
                    code, err, out = compile_and_run(mfc, code_text, tmp)
                    if code is None:
                        bad.append(f"{os.path.basename(page)}: {err}")
            counts["examples"] = examples
            fahr = os.path.join(ROOT, "examples", "fire.fahr")
            asm = os.path.join(tmp, "fire.nfahr")
            done = run([mfc, fahr, "-S", "-o", asm], text=True)
            if done.returncode != 0 or run([os.path.join(NF, "nfas"), asm, "-o", asm + ".nfb"]).returncode != 0:
                bad.append("the fire does not compile")
    if bad:
        print("FAIL gen:\n  " + "\n  ".join(bad[:30]))
        return 1
    print(f"PASS gen: life, {len(PROGRAMS)} programs, {sum(v for k, v in counts.items() if k != 'examples')} model cases, {counts['examples']} examples, on {len(sys.argv) - 1} builds")
    return 0


if __name__ == "__main__":
    sys.exit(main())
