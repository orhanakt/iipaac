#!/usr/bin/env python3
"""
coverage_summary.py - Turns the output of `gcov -n` into a Markdown table
(lines executed per source file and in total). Used by `make coverage`
and the CI workflow.

    python3 tools/coverage_summary.py build/coverage/gcov.txt
"""
import re
import sys


def main():
    text = open(sys.argv[1], encoding="utf-8", errors="replace").read()
    rows = []
    # gcov prints:  File 'src/util.c'
    #               Lines executed:85.00% of 120
    for name, pct, total in re.findall(r"File '([^']+)'\s*\nLines executed:([\d.]+)% of (\d+)", text):
        if not name.startswith("src/"):
            continue   # system headers
        total = int(total)
        rows.append((name, float(pct), total, round(float(pct) * total / 100.0)))
    rows.sort()
    covered = sum(r[3] for r in rows)
    lines = sum(r[2] for r in rows)
    print("# Line coverage (gcov)\n")
    print("Lines executed by all tests, the end-to-end menu tests, a script run and one experiment run.\n")
    print("| File | Lines | Executed | Coverage |")
    print("|---|---:|---:|---:|")
    for name, pct, total, cov in rows:
        print(f"| `{name}` | {total} | {cov} | {pct:.1f}% |")
    if lines:
        print(f"| **Total** | **{lines}** | **{covered}** | **{100.0 * covered / lines:.1f}%** |")
    return 0 if rows else 1


if __name__ == "__main__":
    sys.exit(main())
