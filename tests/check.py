#!/usr/bin/env python3
"""Checks the type checker: what must compile does, and what must be refused is, with the right message. The rules about proof
are what matters most here, so each is tested on both sides of the line.

usage: check.py MFC [MFC ...]
"""
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MAIN = "\ni64 main() { ret 0; }\n"

ACCEPTED = [
    # Ranges and proof from loops.
    "global { u8[8] a; }\nvoid f() { for (i64 i = 0; i < 8; i++) { a[i] = 1; } }",
    "global { u8[8] a; }\nvoid f() { for (i64 i = 7; i >= 0; i--) { a[i] = 1; } }",
    "global { u8[8] a; }\nvoid f() { for (i64 i = 1; i < 7; i++) { a[i - 1] = a[i + 1]; } }",
    "global { u8[8] a; }\nvoid f() { for (i32 i = 0; i < 8; i = i + 1) { a[i] = 1; } }",
    "global { u8[4][8] a; }\nvoid f() { for (i64 y = 0; y < 4; y++) { for (i64 x = 0; x < 8; x++) { a[y][x] = 1; } } }",
    "global { u8[40] a; }\nvoid f() { for (i64 t = 0; t < 10; t++) { a[t * 4 + 3] = 1; } }",
    "global { u8[8] a; }\nvoid f() { for (u8 i = 7; i >= 1; i--) { a[i] = 1; } }",
    "global { u8[8] a; }\nvoid f() { for (u8 i = 0; i < 8; i++) { a[i] = 1; } }",
    "global { u8[8] a; }\nvoid g(i64 x) { }\nvoid f() { for (i64 i = 0; i < 8; i++) { g(i); a[i] = 1; } }",
    "void f(read u8[] s) { for (i64 i = 0; i < s.len; i++) { u8 c = s[i]; } }",
    # Proof from tests.
    "global { i64 in 0..1000 g; u8[4] a; }\nbool f() { g = 900; ret true; }\nvoid h() { if (f() and g < 4) { a[g] = 1; } }",
    "global { u8[4] a; }\nvoid f(i64 in 0..1000 n) { if (n > 3) { ret; } else { a[n] = 1; } a[n] = 2; }",
    "global { u8[4] a; }\nvoid f(i64 in 0..1000 n) { i64 in 0..1000 i = n; if (i > 3) { ret; } else { i = 2; } a[i] = 1; }",
    "global { u8[4] a; }\nvoid f(i64 in 0..1000 n) { if (n < 4) { a[n] = 1; } else { ret; } a[n] = 2; }",
    "global { u8[4] a; }\nvoid f(i64 in 0..1000 n) { i64 x; if (n < 4) { ret; } else { x = 1; } i64 y = x; }",
    "global { u8[8] a; }\nvoid f(i64 i) { if (i is Undefined) { ret; } if (i in 0..8) { a[i] = 1; } }",
    "global { u8[8] a; }\nvoid f(i64 i) { if (i is Undefined) { ret; } if (i >= 0 and i < 8) { a[i] = 1; } }",
    "global { u8[8] a; }\nvoid f(i64 i) { if (i is Undefined) { ret; } if (i < 0 or i >= 8) { ret; } a[i] = 1; }",
    "global { u8[8] a; }\nvoid f(i64 i) { if (i is Undefined) { ret; } if (i >= 0 and i < 8 and a[i] == 0) { a[i] = 1; } }",
    "void f(read u8[] s, i64 i) { if (i is Undefined) { ret; } if (i in 0..s.len) { u8 c = s[i]; } }",
    "global { u8[200] a; }\nvoid f(i8 x) { if (x is Undefined) { ret; } if (x < 0) { } else { a[x] = 1; } }",
    "global { u8[200] a; }\nvoid f(i8 x) { if (x is Undefined) { ret; } if (x >= 0) { a[x] = 1; } }",
    # Undefined spreads, and is handled once.
    "i64 f(i64 a, i64 b) { i64 t = a + b * 2; ret t - 1; }",
    "i64 f(i64 a) { i64 t = a + 1 else { ret 0; }; if (t < 3) { ret 1; } ret t; }",
    "i64 f(i64 a) { i64 t = a + 1 skip; if (t < 3) { ret 1; } ret t; }",
    "i64 f(i64 a) { if (a is Undefined) { ret 0; } if (a < 3) { ret 1; } ret 2; }",
    "i64 f(i64 a) { if (not (a is Undefined)) { if (a < 3) { ret 1; } } ret 2; }",
    "i64 f() { ret Undefined; }",
    "void f() { i64 x = Undefined; x = 3; if (x < 4) { } }",
    "void f() { i64 live = 0; live++; live = live + 1; }",
    # Unsigned wraps, and needs no handling.
    "u64 f(modulo u64 s) { s = s * 3 + 1; if (s < 4) { ret 1; } ret s; }",
    "void f(u8 a, u8 b) { modulo u8 n = a + b; if (n == 3) { } n++; }",
    "void f(u8 a) { u16 s = a as u16 + a as u16; u8 b = (s / 4) as u8; }",
    "void f(u64 a) { u8 b = a as u8; i64 c = 5 as i64; }",
    "void f(u8 a) { u16 s = (u16)a + a as u16; u8 b = (u8)(s / 4); i64 c = (i64)a; if (c < 3) { } }",
    "void f(u8 a) { i64 c = a as i64; if (c < 3) { } }",
    "void f() { u64 s = 18446744073709551615; }",
    # Division.
    "i64 f(i64 a) { ret a / 4; }",
    "i64 f(i64 a, i64 b) { if (b is Undefined) { ret 0; } if (b == 0) { ret 0; } ret 1; }",
    "i64 f(i64 a, i64 b) { if (b is Undefined) { ret 0; } if (b > 0) { ret a / b; } ret 0; }",
    "u64 f(u64 a) { ret a % 10; }",
    "f64 f(f64 a, f64 b) { ret a / b; }",
    # Types.
    "struct P { i64 x; i64 y; }\nvoid f(edit P p) { p.x = 1; }\nvoid g() { P q = 0; f(q); }",
    "struct P { u8[4] c; }\nvoid f(read P p) { u8 a = p.c[3]; }",
    "void f() { bool b = true; if (b and not false) { } if (b != false) { } }",
    "void f() { f64 x = 1.5; f64 y = x * 2.0 + 1; if (x < y) { } }",
    "void f() { i32 x = 5; i8 y = 127; u16 z = 65535; x = 7; }",
    "host void print(read u8[] t) = 1;\nvoid f() { print(\"hi\"); u8[3] b = 0; print(b); }",
    "i64 g(i64 a) { ret f(a); }\ni64 f(i64 a) { ret a; }",
    "i64 f(i64 a) { if (a is Undefined) { ret 0; } else { ret 1; } }",
    "void f() { while (true) { break; } for (;;) { continue; } }",
    # Pointers.
    "struct P { i64 x; }\nvoid f() { P[] * p = alloc<P>(4) else { ret; }; for (i64 i = 0; i < p.len; i++) { p[i].x = 1; } free(p); }",
    "void f() { u8[] * b = alloc<u8>(16) else { ret; }; if (b is Undefined) { ret; } b[0 + 0] = 0 as u8; }" if False else "void f() { u8[] * b = alloc<u8>(16) else { ret; }; free(b); }",
    "struct N { i64 v; N * next; }\nvoid f(N * n) { if (n is Undefined) { ret; } n.v = 1; n.v = 2; }",
    # A variable gets its value on every path.
    "void f(bool b) { i64 x; if (b) { x = 1; } else { x = 2; } i64 y = x; }",
    "void f(bool b) { i64 x; if (b) { x = 1; } else { ret; } i64 y = x; }",
    "void f(bool b) { i64 x; if (b) { ret; } x = 2; i64 y = x; }",
    "void f(bool b) { i64 x; if (b) { x = 1; } else if (not b) { x = 2; } else { x = 3; } i64 y = x; }",
    "void f() { i64 x; x = 1; i64 y = x; for (i64 i = 0; i < 3; i++) { y = x; } }",
    "void f() { u8[4] a = 0; a[0] = 1; u8 b = a[3]; }",
    "struct P { i64 x; }\nvoid f() { P p = 0; p.x = 1; }",
    "global { u8[4] a; i64 g; }\nvoid f() { u8 b = a[1]; i64 c = g; }",
    "global { u8[] *g; }\nvoid f(i64 i) { if (g is Undefined) { ret; } if (i is Undefined) { ret; } if (i in 0..g.len) { g[i] = 1; } }",
    "void f(i64 i) { u8[] *p = alloc<u8>(4) else { ret; }; if (i is Undefined) { ret; } if (i in 0..p.len) { p[i] = 1; } free(p); }",
    "host void print(read u8[] t) = 1;\nvoid f(u8[] *p) { if (p is Undefined) { ret; } print(*p); }",
    "i64 sum(read u8[] x) { ret x.len; }\nvoid f(u8[] *p) { if (p is Undefined) { ret; } i64 n = sum(*p) else { ret; }; }",
    "i64 sum(read u8[] x) { ret x.len; }\ni64 one() { ret 1; }\nvoid two(read u8[] x, i64 n) { }\nvoid f(u8[] *p) { if (p is Undefined) { ret; } two(*p, one()); }",
    "void fill(edit u8[] x) { }\nvoid f(u8[] *p) { if (p is Undefined) { ret; } fill(*p); }",
    "global { u8[4] a; }\nvoid drop(u8[] *p) { if (p is Undefined) { ret; } free(p); }\nvoid use(read u8[] x, u8[] *p) { drop(p); }\nvoid f(u8[] *p) { use(a, p); }",
    "struct S { i64 x; }\ni64 one() { ret 1; }\nvoid f(S *s) { if (s is Undefined) { ret; } s.x = one(); }",
    "void f(u8 a) { if (a < 100) { u8 b = a + 100; } }",
    "void f(u8 a) { u16 b = a as u16 + a as u16 + 1; }",
    "void f(u8 a, u8 b) { modulo u8 c = a + b; c++; }",
    "void f(modulo u8 a, u8 b) { u8 c = a + b; }",
    "u8 f(u8 a) { modulo u8 r = a * 3 - 2; ret r; }",
    "modulo u64 f(u64 a) { ret a * 3; }",
    "void g(modulo u64 x) { }\nvoid f(u64 a) { g(a * 7); }",
    "void f() { for (u8 i = 0; i < 200; i++) { } }",
    "void f() { u64 s = 0; for (u64 i = 0; i < 100; i++) { s = i; } for (u64 j = 10; j > 0; j--) { } }",
    "void f(u8 a) { u8 b = a / 3; u8 c = a % 7; }",
    "global { modulo u32[4] h; }\nvoid f() { h[1] = h[1] * 31 + h[2]; }",
    "void a() { }\nvoid b() { a(); a(); }\nvoid c() { b(); a(); }\nvoid d() { c(); b(); a(); }",
    # Pointers, spelled like C, either way.
    "global { i64 g; }\nvoid f() { i64 *p = &g; *p = 1; i64 ptr q = adr g; i64 x = ptr q; }",
    "void f(i64 *p) { if (p is Undefined) { ret; } *p = 1; i64 x = *p; }",
    "global { u8[4] a; }\nvoid f() { u8 *p = &a[1]; *p = 2; }",
    "struct P { i64 x; }\nglobal { P g; }\nvoid f() { P *p = &g; p.x = 1; P ptr q = &g; (*q).x = 2; }",
    # Labels.
    "@N (8)\n@M (N * 2)\nglobal { u8[M] a; }\nvoid f() { for (i64 i = 0; i < M; i++) { a[i] = 1; } }",
    "@LOOP (for (i64 i = 0; i < 8; i++))\nglobal { u8[8] a; }\nvoid f() { LOOP { a[i] = 1; } }",
    # Range types carry a proof across calls and into memory.
    "global { u8[10] t; }\nu8 f(i64 in 0..10 i) { ret t[i]; }",
    "global { u8[10] t; }\ni64 in 0..10 g() { ret 3; }\nvoid f() { t[g()] = 1; }",
    "i64 f(i64 a, i64 in 1..100 d) { ret a / d; }",
    "global { i8 in -100..101 [8] a; }\ni8 f() { i8 x = a[1]; i8 y = x + x; ret y; }",
    "struct P { i64 in 0..10 x; }\nglobal { u8[10] t; P p; }\nvoid f() { t[p.x] = 1; }",
    "global { i64 in 1..5 g = 3; }\ni64 f() { ret 10 / g; }",
    "i64 f(i64 in 0..10 x) { if (x < 9) { x++; } ret x; }",
    "i64 f(i64 in 0..10 x) { i64 y = x + 100; ret y; }",
    "i64 f(i64 in 0..10 x) { if (x < 200) { ret 1; } ret 0; }",
    "i64 f(read i64[] a) { ret 0; }\nglobal { i64 in 0..10 [4] b; }\ni64 g() { ret f(b); }",
    "i64 f(read i64 in 0..20 [] a) { ret 0; }\nglobal { i64 in 0..10 [4] b; }\ni64 g() { ret f(b); }",
    "void f(edit i64 in 0..10 [4] a) { a[0] = 9; }\nglobal { i64 in 0..10 [4] b; }\nvoid g() { f(b); }",
    "global { i64 in 0..10 g = 1; }\nvoid f() { i64 in 0..10 *p = &g; *p = 4; }",
    "@MAX (16)\nglobal { u8 in 0..MAX [MAX] a; i64 in (-3 * 2)..MAX g; }",
    "void f() { i64 in 0..5 [] *p = alloc<i64 in 0..5>(4); }",
    "i64 f(i64 v) { i64 in 0..10 k = 0; if (v is Undefined) { ret 0; } if (v in 0..10) { k = v; } ret k; }",
    "global { i8 in -127..128 [4] a; u64 in 0..10 g = 9; }",
    "i64 f(i8 a) { if (a is Undefined) { ret 0; } if (a as i64 in 0..5) { ret 1; } ret 0; }",
    "i64 f(i64 in 0..10 x) { if (x > 0) { x--; } ret x; }",
]

# (a program, text the error must contain)
REFUSED = [
    # What a call or a branch changes is not proved any more.
    ("global { i64 g; u8[4] a; }\nvoid f() { g = 2; }\nvoid h() { a[g] = 1; }", "could be Undefined"),
    ("global { i64 in 0..1000 g; u8[4] a; }\nvoid f() { g = 2; }\nvoid h() { a[g] = 1; }", "not proved to be inside"),
    ("global { i64 g; u8[4] a; }\nvoid f() { g = 2; }\nvoid h(u8 n) { if (g < 3) { a[n] = 1; } }", "could be Undefined"),
    ("global { i64 in 0..1000 g; u8[4] a; }\nbool f() { g = 900; ret true; }\nvoid h() { if (g < 4 and f()) { a[g] = 1; } }", "not proved to be inside"),
    ("global { i64 in 0..1000 g; u8[4] a; }\nbool f() { g = 900; ret true; }\nvoid h() { if (g < 4 and not f()) { a[g] = 1; } }", "not proved to be inside"),
    ("global { i64 in 0..1000 g; u8[4] a; }\nbool f() { g = 900; ret true; }\nvoid h() { if (g < 4 and (f() or g == 1)) { a[g] = 1; } }", "not proved to be inside"),
    ("global { i64 in 0..1000 g; u8[4] a; }\nbool f() { g = 900; ret true; }\nvoid h() { if (g >= 4 or f()) { ret; } a[g] = 1; }", "not proved to be inside"),
    ("global { i64 in 0..1000 g; u8[4] a; }\nbool f() { g = 900; ret true; }\nvoid h() { while (g < 4 and f()) { a[g] = 1; } }", "not proved to be inside"),
    ("global { i64 in 0..1000 g; u8[4] a; }\nbool f() { g = 900; ret true; }\nvoid h() { if (g < 4) { bool t = true and f(); a[g] = 1; } }", "not proved to be inside"),
    ("global { i64 in 0..1000 g; u8[4] a; }\ni64 in 0..9 f() { g = 900; ret 4; }\nvoid h() { if (g < f()) { a[g] = 1; } }", "not proved to be inside"),
    ("global { u8[4] a; }\nbool f(edit i64 in 0..1000 n) { n = 900; ret true; }\nvoid h() { i64 in 0..1000 i = 2; if (i < 4 and f(i)) { a[i] = 1; } }", "not proved to be inside"),
    ("global { u8[4] a; }\nvoid f(i64 in 0..1000 n) { i64 in 0..1000 i = n; if (i > 3) { ret; } else { i = 900; } a[i] = 1; }", "not proved to be inside"),
    ("global { u8[4] a; }\nvoid f(i64 in 0..1000 n) { i64 in 0..1000 i = n; if (i < 4) { i = 900; } else { ret; } a[i] = 1; }", "not proved to be inside"),
    # Indexes have to be proved.
    ("global { u8[8] a; }\nvoid f() { a[8] = 1; }", "not proved to be inside"),
    ("global { u8[8] a; }\nvoid f() { a[0 - 1] = 1; }", "not proved to be inside"),
    ("global { u8[8] a; }\nvoid f() { for (i64 i = 0; i < 9; i++) { a[i] = 1; } }", "not proved to be inside"),
    ("global { u8[8] a; }\nvoid f() { for (i64 i = 0; i <= 8; i++) { a[i] = 1; } }", "not proved to be inside"),
    ("global { u8[8] a; }\nvoid f() { for (i64 i = 0; i < 8; i++) { a[i + 1] = 1; } }", "not proved to be inside"),
    ("global { u8[8] a; }\nvoid f() { for (i64 i = 0; i < 8; i++) { a[i - 1] = 1; } }", "not proved to be inside"),
    ("global { u8[8] a; }\nvoid f(i64 i) { a[i] = 1; }", "could be Undefined"),
    ("global { u8[8] a; }\nvoid f(i64 i) { if (i is Undefined) { ret; } a[i] = 1; }", "not proved to be inside"),
    ("global { u8[8] a; }\nvoid f(i64 i) { if (i is Undefined) { ret; } if (i < 8) { a[i] = 1; } }", "not proved to be inside"),
    ("global { u8[8] a; }\nvoid f(u64 i) { a[i] = 1; }", "not proved to be inside"),
    ("void f(read u8[] s, i64 i) { if (i is Undefined) { ret; } u8 c = s[i]; }", "not proved to be inside"),
    ("void f(read u8[] s, read u8[] t) { for (i64 i = 0; i < s.len; i++) { u8 c = t[i]; } }", "not proved to be inside"),
    # A loop that changes its counter proves nothing.
    ("global { u8[8] a; }\nvoid f() { for (i64 i = 0; i < 8; i++) { i = 100; a[i] = 1; } }", "could be Undefined"),
    ("global { u8[8] a; }\nvoid g(edit i64 x) { }\nvoid f() { for (i64 i = 0; i < 8; i++) { g(i); a[i] = 1; } }", "could be Undefined"),
    ("global { u8[8] a; }\nvoid f() { for (i64 i = 0; i < 8; i = i + 2) { a[i] = 1; } }", "could be Undefined"),
    ("global { u8[8] a; }\nvoid f() { i64 i = 0; while (i < 8) { a[i] = 1; i++; } }", "could be Undefined"),
    # A loop whose limit cannot stop it before it wraps proves nothing, as its counter runs past the limit.
    ("global { u8[8] a; }\nvoid f() { for (u8 i = 7; i >= 0; i--) { a[i] = 1; } }", "not proved to be inside"),
    ("global { u8[8] a; }\nvoid f() { for (u8 i = 0; i <= 255; i++) { a[i] = 1; } }", "not proved"),
    ("global { u8[300] a; }\nvoid f() { for (i8 i = 0; i <= 127; i++) { a[i] = 1; } }", "could be Undefined"),
    ("global { u8[8] a; }\nvoid f() { for (u64 i = 7; i >= 0; i--) { a[i] = 1; } }", "not proved to be inside"),
    # Proof ends where it should.
    ("global { u8[8] a; }\nvoid f(i64 i) { if (i is Undefined) { ret; } if (i in 0..8) { } a[i] = 1; }", "not proved to be inside"),
    ("global { u8[8] a; }\nvoid f() { i64 i = 3; a[i] = 1; i = 100; a[i] = 1; }", "not proved to be inside"),
    ("global { u8[8] a; }\nvoid f(bool b) { i64 i = 3; if (b) { i = 100; } a[i] = 1; }", "could be Undefined"),
    ("i64 f(i64 a) { if (a is Undefined) { } if (a < 3) { ret 1; } ret 2; }", "could be Undefined"),
    ("i64 f(i64 a) { if (a is Undefined) { ret 1; } a = a + 1; if (a < 3) { ret 1; } ret 2; }", "could be Undefined"),
    ("global { i64 g; }\ni64 h() { ret 0; }\ni64 f() { if (g is Undefined) { ret 0; } h(); if (g < 3) { ret 1; } ret 2; }", "could be Undefined"),
    # A test only proves what it says, on the branch where it says it.
    ("void f(i64 x) { if (x is Undefined) { if (x < 3) { } } }", "could be Undefined"),
    ("global { u8[8] a; }\nvoid f(i64 i) { if (i is Undefined) { ret; } if (i >= 0 and i < 8) { } else { a[i] = 1; } }", "not proved to be inside"),
    ("global { u8[8] a; }\nvoid f(i64 i) { if (i is Undefined) { ret; } if (i < 0 or i >= 8) { a[i] = 1; } }", "not proved to be inside"),
    ("global { u8[200] a; }\nvoid f(i8 x) { if (x is Undefined) { ret; } if (x >= 0) { } else { a[x] = 1; } }", "not proved to be inside"),
    ("global { u8[200] a; }\nvoid f(i8 x) { if (x is Undefined) { ret; } if (x < 0) { a[x] = 1; } }", "not proved to be inside"),
    # Undefined has to be handled.
    ("void f(i64 a) { if (a < 3) { } }", "could be Undefined"),
    ("void f(i64 a) { i64 b = a + 1; if (b < 3) { } }", "could be Undefined"),
    ("i64 g() { ret 0; }\nvoid f() { if (g() < 3) { } }", "could be Undefined"),
    ("host void p(i64 a) = 1;\nvoid f(i64 a) { p(a); }", "by a host call"),
    ("void f(i64 a) { u8 b = a as u8; }", "cannot hold Undefined"),
    ("void f(i64 a) { i64 b = a else { }; }", "has to leave"),
    ("void f(i64 a) { i64 b = a skip; }", "skip gives Undefined"),
    ("void f(u8 a) { u8 b = a else { ret; }; }", "can never be Undefined"),
    ("void f(u8 a) { if (a is Undefined) { } }", "can never be Undefined"),
    ("void f() { u8 a = Undefined; }", "cannot hold Undefined"),
    ("void f() { bool a = Undefined; }", "cannot hold Undefined"),
    # Division.
    ("i64 f(i64 a, i64 b) { ret a / b; }", "not proved to be non-zero"),
    ("u64 f(u64 a, u64 b) { ret a / b; }", "not proved to be non-zero"),
    ("u64 f(u64 a, u64 b) { ret a % b; }", "not proved to be non-zero"),
    ("i64 f(i64 a) { ret a / 0; }", "not proved to be non-zero"),
    ("void f() { i64 a = 1 / 0; }", "divides by zero"),
    ("f64 f(f64 a) { ret a % 2.0; }", "no % on floats"),
    # No implicit conversions.
    ("void f(u8 a) { u16 b = a; }", "no implicit conversions"),
    ("void f(i32 a) { i64 b = a; }", "no implicit conversions"),
    ("void f(i64 a, u64 b) { i64 c = a + b as i64; u64 d = b + a; }", "no implicit conversions"),
    ("void f(f64 a) { i64 b = a; }", "no implicit conversions"),
    ("void f() { u8 a = 256; }", "does not fit"),
    ("void f() { u8 a = 0 - 1; }", "does not fit"),
    ("void f() { i8 a = 128; }", "does not fit"),
    ("void f() { i8 a = -128; }", "does not fit"),
    ("void f() { i64 a = 18446744073709551615; }", "does not fit"),
    ("void f(i64 a) { if (a is Undefined) { ret; } if (a) { } }", "has to be bool"),
    ("void f(bool a) { a = 1; }", "a number cannot be"),
    # Names and scope.
    ("void f() { x = 1; }", "does not exist"),
    ("void f() { i64 y = a-b; }", "needs spaces"),
    ("void f() { g(); }", "does not exist"),
    ("void f() { i64 x = 1; i64 x = 2; }", "already taken"),
    ("void f(i64 x) { i64 x = 2; }", "already taken"),
    ("void f() { i64 x = 1; { i64 x = 2; } }", "already taken"),
    ("void f() { i64 f = 1; }", "already taken"),
    ("void f() { }\nvoid f() { }", "already taken"),
    ("global { i64 a; }\nvoid f() { i64 a = 1; }", "already taken"),
    ("void f() { { i64 x = 1; } x = 2; }", "does not exist"),
    ("void f() { Q q; }", "type does not exist"),
    ("struct P { i64 x; }\nvoid f() { P p = 0; p.y = 1; }", "no such field"),
    ("struct P { P inner; }", "hold itself by value"),
    ("struct P { i64 x; i64 x; }", "field already exists"),
    # Functions.
    ("i64 f() { }", "without returning"),
    ("i64 f(bool b) { if (b) { ret 1; } }", "without returning"),
    ("void f() { ret 1; }", "returns nothing"),
    ("i64 f() { ret; }", "has to ret"),
    ("void f() { break; }", "not inside a loop"),
    ("void g(i64 a) { }\nvoid f() { g(); }", "too few arguments"),
    ("void g(i64 a) { }\nvoid f() { g(1, 2); }", "too many arguments"),
    ("void g(u8 a) { }\nvoid f(i64 b) { g(b); }", "no implicit conversions"),
    ("void g(read u8[4] a) { }\nvoid f() { u8[3] b = 0; g(b); }", "needs to be"),
    ("void g(edit u8[] a) { }\nvoid f() { g(\"x\"); }", "only be passed to read"),
    ("void g(edit i64 a) { }\nvoid f() { g(1); }", "place in memory"),
    # Read-only and aliasing.
    ("void f(read u8[4] a) { a[0] = 1; }", "read-only"),
    ("void f(read i64 a) { a = 1; }", "read-only"),
    ("void f(read u8 a) { a++; }", "read-only"),
    ("void g(edit u8[] a) { }\nvoid f(read u8[] b) { g(b); }", "read-only"),
    ("void g(edit u8[] a, read u8[] b) { }\nvoid f() { u8[4] c = 0; g(c, c); }", "borrowed twice"),
    # Pointers.
    ("void f(i64[] * p) { p[0] = 1; }", "could be Undefined"),
    ("struct P { i64 x; }\nvoid f(P * p) { p.x = 1; }", "could be Undefined"),
    ("struct P { i64 x; }\nvoid g() { }\nvoid f(P * p) { if (p is Undefined) { ret; } g(); p.x = 1; }", "could be Undefined"),
    ("void f(u8[] * p) { if (p is Undefined) { ret; } free(p); i64 n = p.len; }", "could be Undefined"),
    ("void f() { u8[] * p = alloc<u8>(4); }", ""),
    ("void f() { free(3); }", "takes a pointer"),
    # A variable has to have a value before it is read.
    ("void f() { i64 x; x = x + 1; }", "before it has a value"),
    ("void f() { i64 x; i64 y = x; }", "before it has a value"),
    ("void f() { u8 x; if (x == 1) { } }", "before it has a value"),
    ("void f(bool b) { i64 x; if (b) { x = 1; } i64 y = x; }", "before it has a value"),
    ("void f(bool b) { i64 x; if (b) { } else { x = 1; } i64 y = x; }", "before it has a value"),
    ("void f(bool b) { i64 x; while (b) { x = 1; } i64 y = x; }", "before it has a value"),
    ("void f() { i64 x; for (i64 i = 0; i < 3; i++) { x = 1; } i64 y = x; }", "before it has a value"),
    ("void f(i64 a) { i64 y; i64 t = a else { y = 1; ret; }; i64 z = y; }", "before it has a value"),
    ("void f() { u8[4] a; u8 b = a[0]; }", "before it has a value"),
    ("void f() { u8[4] a; a[0] = 1; }", "before it has a value"),
    ("struct P { i64 x; }\nvoid f() { P p; p.x = 1; }", "before it has a value"),
    ("void g(edit i64 a) { }\nvoid f() { i64 x; g(x); }", "before it has a value"),
    ("void f() { for (i64 i; i < 3; i++) { } }", "before it has a value"),
    # What a pointer points at cannot be freed while it is in use.
    ("void bad(u8[] *p, read u8[] x) { if (p is Undefined) { ret; } free(p); i64 v = x.len; }\nvoid f(u8[] *p) { if (p is Undefined) { ret; } bad(p, *p); }", "could free it"),
    ("global { u8[] *g; }\nvoid drop() { u8[] *p = g; if (p is Undefined) { ret; } free(p); }\nvoid use(read u8[] x) { drop(); }\nvoid f() { u8[] *p = g; if (p is Undefined) { ret; } use(*p); }", "could free it"),
    ("global { u8[] *g; }\nvoid drop() { u8[] *p = g; if (p is Undefined) { ret; } free(p); }\nvoid a(read u8[] x, i64 n) { if (n is Undefined) { ret; } if (n > 0) { b(x, n - 1); } }\nvoid b(read u8[] x, i64 n) { a(x, n); drop(); }\nvoid f() { u8[] *p = g; if (p is Undefined) { ret; } a(*p, 1); }", "could free it"),
    ("global { u8[] *g; }\nvoid fill(edit u8[] x) { u8[] *p = g; if (p is Undefined) { ret; } free(p); }\nvoid f() { u8[] *p = g; if (p is Undefined) { ret; } fill(*p); }", "could free it"),
    ("global { u8[] *g; }\ni64 drop() { u8[] *p = g; if (p is Undefined) { ret 0; } free(p); ret 1; }\nvoid two(read u8[] x, i64 n) { }\nvoid f() { u8[] *p = g; if (p is Undefined) { ret; } two(*p, drop()); }", "could free what another argument"),
    ("struct S { i64 x; }\nglobal { S[] *g; }\ni64 drop() { S[] *p = g; if (p is Undefined) { ret 0; } free(p); ret 1; }\nvoid f(S *s) { if (s is Undefined) { ret; } s.x = drop(); }", "could free what the pointer"),
    ("global { i64[] *g; }\ni64 drop() { i64[] *p = g; if (p is Undefined) { ret 0; } free(p); ret 1; }\nvoid f(i64 *s) { if (s is Undefined) { ret; } *s = drop(); }", "could free what the pointer"),
    ("struct S { i64 x; }\nglobal { S[] *g; }\ni64 drop() { S[] *p = g; if (p is Undefined) { ret 0; } free(p); ret 0; }\nvoid take(S a, i64 n) { }\nvoid f(S *s) { if (s is Undefined) { ret; } take(*s, drop()); }", "could free what another argument"),
    ("global { u8[] *g; u8[4] a; }\nu8 drop() { u8[] *p = g; if (p is Undefined) { ret 0; } free(p); ret 1; }\nvoid f() { u8[4] *p = &a; u8 v = p[drop() % 4]; }", "could free what the pointer"),
    # What free and a call can do to a proof.
    ("void f() { u8[] *p = alloc<u8>(4) else { ret; }; free(p); i64 n = p.len; }", "could be Undefined"),
    ("void f() { u8[] *p = alloc<u8>(4) else { ret; }; u8[] *q = p; free(p); i64 n = q.len; }", "could be Undefined"),
    ("void g() { }\nvoid f() { u8[] *p = alloc<u8>(4) else { ret; }; g(); i64 n = p.len; }", "could be Undefined"),
    ("void f() { u8[] *p = alloc<u8>(4) else { ret; }; for (i64 i = 0; i < 2; i++) { free(p); } }", "could be Undefined"),
    ("global { i64 g; }\nvoid f() { i64 *p = &g; free(p); }", "free takes what alloc gave"),
    ("struct P { i64 x; }\nglobal { P *g; }\nvoid f() { if (g is Undefined) { ret; } i64 *p = &g.x; }", "through a pointer"),
    ("global { u8[] *g; }\nvoid h() { }\nvoid f(i64 i) { if (g is Undefined) { ret; } if (i is Undefined) { ret; } if (i in 0..g.len) { h(); if (g is Undefined) { ret; } g[i] = 1; } }", "not proved to be inside"),
    # Unsigned arithmetic has to be proved not to wrap, unless something modulo says it may.
    ("u8 f(u8 a, u8 b) { ret a + b; }", "could wrap past the ends of"),
    ("void f(u8 a) { u8 b = a - 1; }", "could wrap past the ends of"),
    ("void f(u64 a) { u64 b = a * 2; }", "could wrap past the ends of"),
    ("void f(u8 a) { u8 b = a; b++; }", "could wrap past the ends of"),
    ("void f(u8 a) { u8 b = a; b--; }", "could wrap past the ends of"),
    ("global { u8[4] t; }\nvoid f(modulo u8 a, u8 b) { modulo u8 c = a + t[b + 1]; }", "could wrap past the ends of"),
    ("u8 g(u8 x) { ret x; }\nvoid f(u8 a, u8 b) { modulo u8 c = g(a + b); }", "could wrap past the ends of"),
    ("void f() { modulo i64 x = 1; }", "only an unsigned type can be modulo"),
    ("void f() { modulo modulo u8 x = 1; }", "expected a type here"),
    # MicroFahr proves its stack fits, so a call cycle is refused, however long.
    ("i64 f(i64 n) { ret f(n); }", "lead back to itself"),
    ("i64 f(i64 n) { if (n is Undefined) { ret 0; } if (n <= 0) { ret 0; } ret f(n - 1); }", "lead back to itself"),
    ("i64 g(i64 n) { ret h(n); }\ni64 h(i64 n) { ret g(n); }", "lead back to itself"),
    ("void a() { b(); }\nvoid b() { c(); }\nvoid c() { if (true) { a(); } }", "lead back to itself"),
    ("void a() { }\nvoid f() { a(); }\ni64 main2() { f(); a(); ret main2(); }", "lead back to itself"),
    ("void f() { i64 x = 1; i64 *p = &x; }", "only a global's address"),
    ("void f(i64 a) { i64 ptr p = adr a; }", "only a global's address"),
    ("void f(i64 *p) { i64 x = *p; }", "could be Undefined"),
    ("void f() { i64 x = 1; i64 y = *x; }", "only a pointer can be followed"),
    ("void f() { i64 *p = 3 as i64; }", "no implicit conversions"),
    ("global { i64 g; }\nvoid f() { i64 x = &g; }", "no implicit conversions"),
    # Global initial values, and main.
    ("global { i64 a = 1 + b; }", "does not exist"),
    ("host void a() = 1;\nhost void b() = 1;", "capability is already used"),
    # Range types: every write is proved inside the range.
    ("i64 f(i64 in 0..10 x) { ret x; }\ni64 g() { i64 a = 50; ret f(a); }", "not proved to be inside"),
    ("i64 f(i64 in 0..10 x) { ret x; }\ni64 g(i64 a) { ret f(a); }", "not proved to be inside"),
    ("i64 f(i64 in 0..10 x) { ret x; }\ni64 g() { ret f(10); }", "does not fit in"),
    ("i64 f(i64 in 0..10 x) { ret x; }\ni64 g(i64 a) { if (a is Undefined) { ret 0; } if (a in -1..5) { ret f(a); } ret 0; }", "not proved to be inside"),
    ("i64 f(i64 in 0..10 x) { ret x; }\ni64 g(i64 a) { if (a is Undefined) { ret 0; } if (a in 5..11) { ret f(a); } ret 0; }", "not proved to be inside"),
    ("i64 in 0..10 f(i64 x) { ret x; }", "not proved to be inside"),
    ("i64 in 0..10 f() { ret Undefined; }", "cannot hold Undefined"),
    ("i64 in 0..10 f() { i64 a = 2; i64 in 0..10 x = a skip; ret x; }", "nothing to handle"),
    ("void f() { i64 in 0..10 x = 3; if (x is Undefined) { } }", "can never be Undefined"),
    ("i64 f(i64 in 0..10 x) { x++; ret x; }", "could step outside"),
    ("i64 f(i64 in 0..10 x) { x--; ret x; }", "could step outside"),
    ("i64 f() { i64 s = 0; for (i64 in 0..10 i = 0; i < 10; i++) { s = s + i; } ret s; }", "could step outside"),
    ("i64 f(i64 in 0..10 x) { x = x + 1; ret x; }", "not proved to be inside"),
    ("global { i8 in -10..11 [4] a; }\nvoid f() { i8 v = 20; a[0] = v; }", "not proved to be inside"),
    ("struct P { i64 in 0..10 x; }\nglobal { P p; }\nvoid f(i64 v) { p.x = v; }", "not proved to be inside"),
    ("global { i8 in 1..5 [4] a; }", "elements start at 0"),
    ("struct P { i64 in 1..5 x; }", "fields start at 0"),
    ("global { i64 in 1..5 g; }", "no initial value starts at 0"),
    ("global { i64 in 0..5 g = 9; }", "does not fit in"),
    ("void f() { i64 in 0..5 [] *p = alloc<i64 in 1..5>(4); }", "alloc gives cleared memory"),
    ("void f(edit i64[4] a) { a[0] = 99; }\nglobal { i64 in 0..10 [4] b; }\nvoid g() { f(b); }", "needs to be"),
    ("void f(edit i64 x) { x = 99; }\nvoid g() { i64 in 0..10 k = 1; f(k); }", "needs to be"),
    ("i64 f(read i64 in 0..5 [] a) { ret 0; }\nglobal { i64 in 0..10 [4] b; }\ni64 g() { ret f(b); }", "needs to be"),
    ("i64 f(read i64 in 0..5 x) { ret 0; }\ni64 g(i64 a) { if (a is Undefined) { ret 0; } ret f(a); }", "needs to be"),
    ("global { i64 in 0..10 g = 1; }\nvoid f() { i64 *p = &g; *p = 99; }", "no implicit conversions"),
    ("global { i64 in 0..10 [4] a; i64[4] b; }\nvoid f() { a = b; }", "no implicit conversions"),
    ("global { modulo u8 in 0..10 g; }", "cannot also have a range"),
    ("global { i64 in 5..5 g = 5; }", "this range is empty"),
    ("global { i8 in 0..200 g; }", "this range does not fit"),
    ("global { u64 in 0..10 g = 18446744073709551615; }", "does not fit in"),
    ("global { u64 in 0..10 g = 50; }", "does not fit in"),
    ("global { i8 in 0..129 g; }", "this range does not fit"),
    ("global { i8 in -128..0 g = -1; }", "this range does not fit"),
    ("global { bool in 0..1 g; }", "only an integer type"),
    ("global { i64 in 0..n g; }", "ends are numbers"),
    ("host i64 in 0..10 now() = 6;", "result cannot have a range"),
    ("host void p(i64 in 0..10 x) = 1;", "parameters cannot have a range"),
    ("struct E { u8 in 0..3 k; }\nhost void p(edit E e) = 5;", "parameters cannot have a range"),
]

NO_MAIN = [
    ("void f() { }", "needs a main"),
    ("void main() { }", "i64 main()"),
    ("i64 main(i64 a) { ret 0; }", "i64 main()"),
]


def run(mfc, source):
    with tempfile.NamedTemporaryFile("w", suffix=".mfahr", delete=False, encoding="utf8") as f:
        f.write(source)
    done = subprocess.run([mfc, "--check", f.name], capture_output=True, text=True, encoding="utf8", errors="replace")
    os.unlink(f.name)
    return done


def check_format(mfc):
    """An error shows where it is, what is wrong, its line with a caret under the place, a fix, and a page."""
    with tempfile.NamedTemporaryFile("w", suffix=".mfahr", delete=False) as f:
        f.write("i64 main() {\n\tu8[4] a = 0;\n\ti64 i = 5;\n\tret a[i] as i64;\n}\n")
    done = subprocess.run([mfc, "--check", f.name], capture_output=True, text=True)
    os.unlink(f.name)
    lines = done.stderr.split("\n")
    want = [f"{f.name}:4:8: error: this index is not proved to be inside the array, whose length is 4",
            "    4 | \tret a[i] as i64;",
            "      | \t      ^",
            "   fix: test it first, like if (i in 0..4)",
            "   see: docs/reference/proof.md"]
    if done.returncode != 1 or lines[:5] != want:
        return [f"the error format: got {lines[:5]!r}"]
    return []


def main():
    ok = True
    refused = [r for r in REFUSED if r[1]]
    for mfc in sys.argv[1:]:
        for name in ["life", "fire"]:
            done = subprocess.run([mfc, "--check", os.path.join(ROOT, "examples", name + ".mfahr")],
                                  capture_output=True, text=True)
            if done.returncode != 0:
                print(f"FAIL {name}.mfahr does not check: {done.stderr.strip()}")
                ok = False
        for source in ACCEPTED:
            done = run(mfc, source + MAIN)
            if done.returncode != 0:
                print(f"FAIL should compile: {source!r}\n     {done.stderr.strip().split(': ', 1)[-1]}")
                ok = False
        for source, want in refused:
            done = run(mfc, source + MAIN)
            if done.returncode != 1 or want not in done.stderr:
                print(f"FAIL should be refused with {want!r}: {source!r}\n     exit {done.returncode}: {done.stderr.strip().split(': ', 1)[-1]}")
                ok = False
        for source, want in NO_MAIN:
            done = run(mfc, source)
            if done.returncode != 1 or want not in done.stderr:
                print(f"FAIL should be refused with {want!r}: {source!r}\n     exit {done.returncode}: {done.stderr.strip()}")
                ok = False
        for problem in check_format(mfc):
            print(f"FAIL {problem}")
            ok = False
    if ok:
        print(f"PASS check: 2 examples, {len(ACCEPTED)} accepted, {len(refused) + len(NO_MAIN)} refused, the error format, on {len(sys.argv) - 1} builds")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
