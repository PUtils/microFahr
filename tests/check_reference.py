#!/usr/bin/env python3
"""Fails unless the language reference covers everything in the language, and its examples do what they say. A page is required for every keyword, type
and symbol the lexer knows. An example marked fahr has to compile, and one marked fahr-refused has to be refused.

usage: check_reference.py MFC
"""
import glob
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
REF = os.path.join(ROOT, "docs", "reference")

KEYWORD_PAGE = {"const": "const", "host": "host", "global": "global", "struct": "struct", "ngc": "gc-ngc", "gc": "gc-ngc", "read": "read",
                "edit": "edit", "if": "if", "else": "if", "while": "while", "for": "for", "in": "in", "ret": "ret", "break": "break",
                "continue": "continue", "skip": "skip", "as": "as", "is": "is", "and": "and", "or": "or", "not": "not", "true": "true-false",
                "false": "true-false", "Undefined": "undefined", "alloc": "alloc", "ptr": "ptr", "adr": "ptr"}
SYMBOL_PAGE = {"..": "in", "++": "increment", "--": "increment", "==": "equal", "!=": "not-equal", "<=": "less-equal", ">=": "greater-equal",
               "<<": "bitwise", ">>": "bitwise", "(": "call", ")": "call", "{": "if", "}": "if", "[": "index-operator", "]": "index-operator",
               ",": "call", ";": "assign", ".": "member", "?": "undefined", "=": "assign", "<": "less", ">": "greater", "+": "add", "-": "subtract",
               "*": "multiply", "/": "divide", "%": "remainder", "&": "and", "|": "or", "!": "not", "^": "bitwise"}
REQUIRED = ["arrays", "labels", "operators", "proof", "names", "literals", "comments", "main", "free", "range"]


def main():
    mfc = sys.argv[1]
    bad = []
    with open(os.path.join(ROOT, "src", "lex.c")) as f:
        lex = f.read()
    keywords = re.findall(r'\{"(\w+)", T_', lex[lex.index("KEYWORDS[]"):lex.index("VAGUE_TYPES")])
    symbols = re.findall(r'\{"([^"\w]+)", T_', lex[lex.index("TABLE[]"):])
    pages = {os.path.basename(p)[:-3] for p in glob.glob(os.path.join(REF, "*.md"))}
    for word in keywords:
        page = KEYWORD_PAGE.get(word, word)
        if page not in pages:
            bad.append(f"keyword {word} has no page {page}.md")
    for sym in symbols:
        page = SYMBOL_PAGE.get(sym)
        if page is None or page not in pages:
            bad.append(f"symbol {sym} has no page")
    for page in REQUIRED:
        if page not in pages:
            bad.append(f"{page}.md is missing")
    with open(os.path.join(REF, "README.md"), encoding="utf8") as f:
        index = f.read()
    examples = 0
    for page in sorted(pages - {"README"}):
        if f"({page}.md)" not in index:
            bad.append(f"{page}.md is not in the index")
        with open(os.path.join(REF, page + ".md"), encoding="utf8") as f:
            text = f.read()
        if "## Description" not in text:
            bad.append(f"{page}.md has no Description")
        for link in re.findall(r"\]\(([\w-]+)\.md\)", text):
            if link not in pages:
                bad.append(f"{page}.md links to {link}.md, which does not exist")
        for kind, code in re.findall(r"```(fahr(?:-refused)?)\n(.*?)```", text, re.S):
            examples += 1
            with tempfile.NamedTemporaryFile("w", suffix=".mfahr", delete=False, encoding="utf8") as f:
                f.write(code)
            done = subprocess.run([mfc, "--check", f.name], capture_output=True, text=True, encoding="utf8", errors="replace")
            os.unlink(f.name)
            if kind == "fahr" and done.returncode != 0:
                bad.append(f"{page}.md: its example does not compile: {done.stderr.strip().split(': ', 1)[-1]}")
            if kind == "fahr-refused" and done.returncode != 1:
                bad.append(f"{page}.md: its example should be refused, and exited {done.returncode}")
    if examples == 0:
        bad.append("no examples were found, so this checked nothing")
    # Every error's reference page has to exist, and every entry in the table has to match a message the compiler can still give.
    sources = ""
    for path in glob.glob(os.path.join(ROOT, "src", "*.c")):
        with open(path, encoding="utf8") as f:
            sources += f.read()
    hints = re.findall(r'\{"([^"]+)", "([\w-]+)", (?:"[^"]*"|NULL)\},', sources)
    if len(hints) < 50:
        bad.append(f"found only {len(hints)} entries in the error table, so it was not read")
    # Read as C does: comments first, then character literals such as '"', which would otherwise throw the string matching out of step.
    code = re.sub(r"/\*.*?\*/", "", sources, flags=re.S)
    code = re.sub(r"'(?:\\.|[^'\\])'", "", code)
    messages = re.findall(r'"((?:[^"\\]|\\.)*)"', code)
    for starts, page in hints:
        if page not in pages:
            bad.append(f"the error starting {starts!r} points at {page}.md, which does not exist")
        if not any(m.startswith(starts) and m != starts for m in messages) and messages.count(starts) < 2:
            bad.append(f"no message starts {starts!r}, so its entry in the error table is dead")
    if bad:
        print("FAIL reference:\n  " + "\n  ".join(bad))
        return 1
    print(f"PASS reference: {len(pages) - 1} pages, {examples} examples")
    return 0


if __name__ == "__main__":
    sys.exit(main())
