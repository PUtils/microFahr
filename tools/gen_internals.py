#!/usr/bin/env python3
"""Writes docs/internals from the documentation blocks in src/, so the source stays the one place they are written. With --check it
fails if what is there has drifted.

usage: gen_internals.py [--check]
"""
import glob
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BLOCK = re.compile(r"/\* (\w+)\n((?: \*[^\n]*\n)+?) \*/\n(?:static )?[A-Za-z_]")


def render(path):
    with open(os.path.join(ROOT, path)) as f:
        text = f.read()
    first = re.match(r"/\*(.*?)\*/", text, re.S)
    out = [f'<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>{path}</code></h1>\n', " ".join(first.group(1).split()) + "\n"]
    names = []
    for m in BLOCK.finditer(text):
        name = m.group(1)
        names.append(name)
        lines = [l[3:] if l.startswith(" * ") else "" for l in m.group(2).splitlines()]
        out.append(f"## `{name}`\n")
        i = 0
        while i < len(lines) and not lines[i].strip():
            i += 1
        out.append("```c\n" + lines[i].strip() + "\n```\n")
        body = []
        for line in lines[i + 1:]:
            if line in ("Parameters", "Return value", "Errors", "Notes", "Example"):
                body.append(f"\n**{line}**\n")
            elif line.startswith("  "):
                body.append("- " + line.strip() if line.strip() else "")
            else:
                body.append(line)
        out.append("\n".join(body).strip() + "\n")
    return "\n".join(out), names


def main():
    check = "--check" in sys.argv
    want = {}
    index = '<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> The compiler\'s functions</h1>\n\n' + "Generated from the documentation blocks in `src/`, by `tools/gen_internals.py`. Edit the source, not these pages.\n\n"
    count = 0
    for path in sorted(glob.glob(os.path.join(ROOT, "src", "*.c")) + glob.glob(os.path.join(ROOT, "host", "*.c"))):
        rel = os.path.relpath(path, ROOT)
        page, names = render(rel)
        base = os.path.basename(rel)[:-2]
        want[f"docs/internals/{base}.md"] = page
        index += f"- [`{rel}`]({base}.md): {len(names)} functions\n"
        count += len(names)
    want["docs/internals/README.md"] = index
    bad = []
    for rel, content in want.items():
        full = os.path.join(ROOT, rel)
        if check:
            have = open(full).read() if os.path.exists(full) else None
            if have != content:
                bad.append(rel)
        else:
            os.makedirs(os.path.dirname(full), exist_ok=True)
            with open(full, "w") as f:
                f.write(content)
    if bad:
        print("FAIL internals: out of date, run tools/gen_internals.py: " + ", ".join(bad))
        return 1
    print(f"{'PASS' if check else 'wrote'} internals: {count} functions")
    return 0


if __name__ == "__main__":
    sys.exit(main())
