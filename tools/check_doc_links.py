#!/usr/bin/env python3
"""
check_doc_links.py - keep the code links in docs/*.md pointing at the right lines.

A link like [`serial_poll`](../firmware/CM4/Core/Src/serial.c#L52) is correct when line 52
of that file contains the name (the first identifier in the link text). Code changes move
lines, so after editing the firmware run:

  python3 tools/check_doc_links.py            # report broken links
  python3 tools/check_doc_links.py --fix      # move each broken link to the right line

--fix looks for the name in the same file: for a bare name (a function) it prefers the
line where the function is defined, otherwise (a call such as `name(...)` or a statement)
the occurrence nearest to the old line.
"""
import argparse
import glob
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LINK = re.compile(r"\[([^\]]+)\]\(([^)#\s]+)(?:#L(\d+))?\)")
IDENT = re.compile(r"[A-Za-z_][A-Za-z0-9_]*")


def is_definition(line, name):
    """A function definition starts in column 0 and is not a declaration (no ';')."""
    return (bool(line) and not line[0].isspace() and re.search(r"\b%s\s*\(" % re.escape(name), line)
            is not None and not line.rstrip().endswith(";"))


def check_file(doc, fix):
    text = open(doc, encoding="utf-8").read()
    base = os.path.dirname(doc)
    broken, fixed, ok, cache = [], 0, 0, {}

    def repl(m):
        nonlocal fixed, ok
        label, rel, num = m.group(1), m.group(2), m.group(3)
        if rel.startswith(("http:", "https:", "mailto:")):
            return m.group(0)
        path = os.path.normpath(os.path.join(base, rel))
        if not os.path.exists(path):
            broken.append(f"{label} -> {rel}: file not found")
            return m.group(0)
        if num is None:
            ok += 1
            return m.group(0)
        names = IDENT.findall(label.replace("`", ""))
        if not names:
            ok += 1
            return m.group(0)
        name = names[0]
        if path not in cache:
            cache[path] = open(path, encoding="utf-8", errors="replace").read().splitlines()
        lines, n = cache[path], int(num)
        if 1 <= n <= len(lines) and re.search(r"\b%s\b" % re.escape(name), lines[n - 1]):
            ok += 1
            return m.group(0)
        # Broken: find the right line.
        hits = [i + 1 for i, l in enumerate(lines) if re.search(r"\b%s\b" % re.escape(name), l)]
        after = text[m.end():m.end() + 2]
        bare = label.strip("`") == name and not after.startswith(("`(", "("))
        if bare:
            defs = [i for i in hits if is_definition(lines[i - 1], name)]
            hits = defs or hits
        if not hits:
            broken.append(f"{label} -> {rel}#L{num}: '{name}' not found in the file")
            return m.group(0)
        new = min(hits, key=lambda i: abs(i - n))
        broken.append(f"{label} -> {rel}#L{num}: should be #L{new}")
        if fix:
            fixed += 1
            return f"[{label}]({rel}#L{new})"
        return m.group(0)

    new_text = LINK.sub(repl, text)
    if fix and new_text != text:
        open(doc, "w", encoding="utf-8").write(new_text)
    return ok, broken, fixed


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("docs", nargs="*", help="Markdown files (default: docs/*.md)")
    ap.add_argument("--fix", action="store_true", help="rewrite broken line numbers")
    args = ap.parse_args()
    docs = args.docs or sorted(glob.glob(os.path.join(ROOT, "docs", "*.md")))
    total_broken = 0
    for doc in docs:
        ok, broken, fixed = check_file(doc, args.fix)
        rel = os.path.relpath(doc, ROOT)
        print(f"{rel}: {ok} links OK, {len(broken)} wrong" + (f", {fixed} fixed" if args.fix else ""))
        for b in broken:
            print("   ", b)
        total_broken += len(broken) - (fixed if args.fix else 0)
    return 1 if total_broken else 0


if __name__ == "__main__":
    sys.exit(main())
