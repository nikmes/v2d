#!/usr/bin/env python3
"""Fail unless every public function in include/raylib.h and include/v2d.h is listed in docs/api.md."""
import re
import sys


def clean(t):
    t = re.sub(r'/\*.*?\*/', '', t, flags=re.S)
    t = re.sub(r'//[^\n]*', '', t)
    t = re.sub(r'^\s*#.*$', '', t, flags=re.M)
    t = re.sub(r'extern\s+"C"\s*\{', '', t)
    t = t.replace('{', ' ').replace('}', ' ')
    return t


def functions(text):
    out = []
    for stmt in clean(text).split(';'):
        s = ' '.join(stmt.split())
        if '(' not in s or s.startswith('typedef'):
            continue
        m = re.match(r'^(?:extern\s+"C"\s+)?(?:[A-Za-z_][\w]*\s+|\*\s*)+([A-Za-z_]\w*)\s*\(', s)
        if m:
            out.append(m.group(1))
    return out


def main():
    names = functions(open('include/raylib.h').read()) + functions(open('include/v2d.h').read())
    doc = open('docs/api.md').read()
    missing = []
    for n in sorted(set(names)):
        if not re.search(r'\b' + re.escape(n) + r'\b', doc):
            missing.append(n)
    if missing:
        print('docs/api.md is missing public functions:', ', '.join(missing), file=sys.stderr)
        return 1
    print(f'check_api_docs: ok ({len(set(names))} public functions documented)')
    return 0


if __name__ == '__main__':
    sys.exit(main())
