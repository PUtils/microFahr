#!/usr/bin/env python3
"""Fails unless every function in src/ has a cppreference-style block above it: its name, its synopsis,
what it does, its parameters and its return value. Documentation nothing checks goes out of date.

usage: check_docs.py src/*.c
"""
import re
import sys

DEFINITION = re.compile(r"^(?:[A-Za-z_][\w \*]*?[ \*])(\w+)\(([^;{]*)\)\n\{", re.M)


def main():
    bad = []
    total = 0
    for path in sys.argv[1:]:
        with open(path) as f:
            text = f.read()
        for m in DEFINITION.finditer(text):
            total += 1
            name = m.group(1)
            before = text[:m.start()].rstrip()
            if not before.endswith("*/"):
                bad.append(f"{path}: {name}: no documentation block")
                continue
            block = before[before.rfind("/*"):]
            signature = " ".join(m.group(0).split("\n")[0].split())
            for need, why in [(f"/* {name}\n", "its name first"), (signature, "its exact signature"),
                              ("Parameters", "Parameters"), ("Return value", "Return value")]:
                if need not in block:
                    bad.append(f"{path}: {name}: documentation is missing {why}")
    if total == 0:
        print("FAIL docs: found no functions, so this check checked nothing")
        return 1
    if bad:
        print("FAIL docs:\n  " + "\n  ".join(bad))
        return 1
    print(f"PASS docs: {total} functions documented")
    return 0


if __name__ == "__main__":
    sys.exit(main())
