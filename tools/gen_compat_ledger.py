#!/usr/bin/env python3
"""Generate/check the raylib compatibility ledger (docs/raylib-compat-ledger.md).

Baseline: third_party/raylib_ref/raylib-6.5-dev.h (raylib 6.5-dev).
Previous: third_party/raylib_ref/raylib-6.2.h (for the baseline delta section).
Target:   include/raylib.h and include/v2d.h.

Usage:
    python3 tools/gen_compat_ledger.py            # (re)write docs/raylib-compat-ledger.md
    python3 tools/gen_compat_ledger.py --check    # fail if the checked-in ledger is stale
    python3 tools/gen_compat_ledger.py --baseline PATH --previous PATH --out PATH
"""
import argparse
import hashlib
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

DEFAULT_BASELINE = 'third_party/raylib_ref/raylib-6.5-dev.h'
DEFAULT_PREVIOUS = 'third_party/raylib_ref/raylib-6.2.h'
DEFAULT_OUT = 'docs/raylib-compat-ledger.md'
V2D_RAYLIB = 'include/raylib.h'
V2D_EXT = 'include/v2d.h'

TYPE_KEYWORDS = {
    'void', 'char', 'short', 'int', 'long', 'float', 'double', 'signed', 'unsigned',
    'bool', '_Bool', 'const', 'volatile', 'restrict', 'struct', 'enum', 'union',
    'size_t', 'int8_t', 'int16_t', 'int32_t', 'int64_t', 'uint8_t', 'uint16_t',
    'uint32_t', 'uint64_t', 'ssize_t', 'ptrdiff_t',
}


def clean(text):
    t = re.sub(r'/\*.*?\*/', '', text, flags=re.S)
    t = re.sub(r'//[^\n]*', '', t)
    t = re.sub(r'^\s*#.*$', '', t, flags=re.M)
    t = re.sub(r'extern\s+"C"\s*\{', '', t)
    return t.replace('{', ' ').replace('}', ' ')


def parse_functions(text, macro=None):
    """Return {name: (return_type, args)} preserving parameter names."""
    out = {}
    for stmt in clean(text).split(';'):
        s = ' '.join(stmt.split())
        if '(' not in s or s.startswith('typedef'):
            continue
        if macro and macro not in s:
            continue
        m = re.match(r'^(?:RLAPI\s+)?(?:extern\s+"C"\s+)?(.+?)\b([A-Za-z_]\w*)\s*\((.*)\)\s*$', s)
        if m:
            out[m.group(2)] = (m.group(1).strip(), m.group(3).strip())
    return out


def parse_function_sections(text):
    """Map function name -> nearest raylib.h section comment title."""
    lines = text.splitlines()
    cur = '(none)'
    out = {}
    for line in lines:
        st = line.strip()
        if st.startswith('//'):
            title = st.lstrip('/').strip()
            if not title or title.startswith('-') or title.startswith('NOTE') \
                    or title.startswith('WARNING') or "heuristic" in title:
                continue
            if len(title) < 80 and ' ' in title and not title.startswith('*') \
                    and '(' not in title:
                cur = title
        if st.startswith('RLAPI'):
            m = re.search(r'\b([A-Za-z_]\w*)\s*\(', st)
            if m:
                out[m.group(1)] = cur
    return out


_3D_NAMES = {
    'GetScreenToWorldRay', 'GetScreenToWorldRayEx', 'GetWorldToScreen',
    'GetWorldToScreenEx', 'GetCameraMatrix', 'UpdateCamera', 'UpdateCameraPro',
    'BeginMode3D', 'EndMode3D', 'BeginShaderMode', 'EndShaderMode',
    'BeginVrStereoMode', 'EndVrStereoMode',
}
_2D_STATE_NAMES = {
    'ClearBackground', 'BeginDrawing', 'EndDrawing', 'BeginMode2D', 'EndMode2D',
    'BeginTextureMode', 'EndTextureMode', 'BeginBlendMode', 'EndBlendMode',
    'BeginScissorMode', 'EndScissorMode', 'GetWorldToScreen2D',
    'GetScreenToWorld2D', 'GetCameraMatrix2D',
}


def ledger_category(name, section):
    """Coarse area grouping for the progress ledger (derived from raylib.h sections)."""
    if name.startswith('PSP_'):
        return 'PSP platform / renderer (6.5-dev)'
    if name in _3D_NAMES:
        return '3D / shaders / VR / automation'
    if name in _2D_STATE_NAMES:
        return '2D drawing / shapes / camera'
    sec = section or ''
    if any(k in sec for k in ('VR stereo', 'Shader management', 'Automation events',
                              'Basic geometric 3D shapes', 'Model ', 'Mesh ',
                              'Material ', 'Model animations', 'Collision detection')):
        return '3D / shaders / VR / automation'
    if any(k in sec for k in ('Audio', 'Wave/Sound', 'Music')):
        return 'Audio'
    if any(k in sec for k in ('Window-related', 'Cursor-related', 'Input-related',
                              'Gestures', 'Screenshots')):
        return 'Window / input / desktop'
    if any(k in sec for k in ('Image ', 'Texture ', 'Color/pixel')):
        return 'Textures / images / color'
    if any(k in sec for k in ('Font ', 'Text ')):
        return 'Text / fonts'
    if any(k in sec for k in ('Basic shapes', 'Splines', 'Spline segment',
                              'Set texture and rectangle')):
        return '2D drawing / shapes / camera'
    if any(k in sec for k in ('File ', 'Compression', 'Timing', 'Custom frame',
                              'Random', 'Misc.', 'Logging', 'Memory')):
        return 'Core / files / system'
    return 'Core / files / system'


def parse_typedefs(text):
    out = set()
    t = re.sub(r'/\*.*?\*/', '', text, flags=re.S)
    t = re.sub(r'//[^\n]*', '', t)
    for m in re.finditer(r'\}\s*([A-Za-z_]\w*)\s*;', t):
        name = m.group(1)
        if name not in TYPE_KEYWORDS:
            out.add(name)
    return out


def header_version(text):
    m = re.search(r'#define\s+RAYLIB_VERSION\s+"([^"]+)"', text)
    return m.group(1) if m else 'unknown'


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        h.update(f.read())
    return h.hexdigest()


def normalize_args(args):
    return ' '.join(args.split())


def type_tokens(args):
    """Drop parameter names, keeping only the type tokens (for signature matching)."""
    if args.strip() in ('', 'void'):
        return ''
    result = []
    for raw in args.split(','):
        p = ' '.join(raw.split())
        if p in ('void', '...', ''):
            result.append(p)
            continue
        toks = p.split(' ')
        last = toks[-1]
        stars = ''
        while last.startswith('*'):
            stars += '*'
            last = last[1:]
        if not re.match(r'^[A-Za-z_]\w*$', last) or last in TYPE_KEYWORDS:
            result.append(p)
            continue
        if len(toks) == 1:
            result.append(p)
            continue
        prev = toks[-2]
        prev_base = prev.rstrip('*')
        if prev_base in ('struct', 'enum', 'union'):
            result.append(p)
            continue
        if stars:
            result.append(' '.join(toks[:-1]) + ' ' + stars)
        elif prev_base in TYPE_KEYWORDS or re.match(r'^[A-Z]', prev_base) or prev_base in (
                'size_t', 'int8_t', 'int16_t', 'int32_t', 'int64_t', 'uint8_t',
                'uint16_t', 'uint32_t', 'uint64_t'):
            result.append(' '.join(toks[:-1]))
        else:
            result.append(p)
    return ', '.join(result)


def signature(ret, name, args):
    return f'{ret} {name}({args});'.replace(' * ', ' *').strip()


def compare_signature(rl, vd):
    """Return 'exact', 'param-names', or 'types-differ'."""
    if (normalize_args(rl[0]), normalize_args(rl[1])) == (normalize_args(vd[0]), normalize_args(vd[1])):
        return 'exact'
    if normalize_args(rl[0]) == normalize_args(vd[0]) and \
            type_tokens(rl[1]) == type_tokens(vd[1]):
        return 'param-names'
    return 'types-differ'


def esc(text):
    return text.replace('|', '\\|')


def build_ledger(root, baseline_path, previous_path):
    base_file = os.path.join(root, baseline_path)
    prev_file = os.path.join(root, previous_path)
    base_text = open(base_file).read()
    prev_text = open(prev_file).read() if os.path.exists(prev_file) else None
    v2d_text = open(os.path.join(root, V2D_RAYLIB)).read()
    ext_text = open(os.path.join(root, V2D_EXT)).read()

    rl = parse_functions(base_text, 'RLAPI')
    sections = parse_function_sections(base_text)
    v2d = parse_functions(v2d_text)
    ext = parse_functions(ext_text)

    base_version = header_version(base_text)
    prev_version = header_version(prev_text) if prev_text else None
    prev = parse_functions(prev_text, 'RLAPI') if prev_text else {}

    shared = sorted(set(rl) & set(v2d))
    absent = sorted(set(rl) - set(v2d))
    superset = sorted(set(v2d) - set(rl))

    match = {n: compare_signature(rl[n], v2d[n]) for n in shared}
    exact = [n for n in shared if match[n] == 'exact']
    param_names = [n for n in shared if match[n] == 'param-names']
    mismatched = [n for n in shared if match[n] == 'types-differ']

    # category stats over the baseline
    cats = {}
    for n in sorted(rl):
        cat = ledger_category(n, sections.get(n, ''))
        cats.setdefault(cat, {'total': 0, 'exact': 0, 'param': 0, 'mismatch': 0, 'absent': 0})
        c = cats[cat]
        c['total'] += 1
        if n in absent:
            c['absent'] += 1
        elif match[n] == 'exact':
            c['exact'] += 1
        elif match[n] == 'param-names':
            c['param'] += 1
        else:
            c['mismatch'] += 1

    new_in_base = sorted(set(rl) - set(prev)) if prev else []
    removed_in_base = sorted(set(prev) - set(rl)) if prev else []
    changed_in_base = sorted(n for n in (set(rl) & set(prev)) if rl[n] != prev[n])

    base_types = parse_typedefs(base_text)
    v2d_types = parse_typedefs(v2d_text)
    shared_types = sorted(base_types & v2d_types)
    absent_types = sorted(base_types - v2d_types)

    out = []
    w = out.append
    w('# raylib compatibility ledger')
    w('')
    w('> Generated by `tools/gen_compat_ledger.py` from the vendored reference header — do')
    w('> not edit by hand. Run `python3 tools/gen_compat_ledger.py` after changing')
    w('> `include/raylib.h`/`include/v2d.h`; `scripts/check_release.sh` runs `--check` so')
    w('> the ledger cannot go stale.')
    w('')
    w(f'- **Tracking baseline:** raylib **{base_version}** (`{baseline_path}`, '
      f'sha256 `{sha256_file(base_file)[:16]}…`)')
    if prev_text:
        w(f'- **Previous documented baseline:** raylib **{prev_version}** (`{previous_path}`)')
    w(f'- **v2d public headers:** `{V2D_RAYLIB}` and `{V2D_EXT}`')
    w('- **Rule:** a function is *implemented* only when it is declared with the baseline')
    w('  signature in `include/raylib.h`; absent functions are deliberately not declared')
    w('  (calling one is a compile error, never a silent no-op).')
    w('')
    w('## Summary')
    w('')
    w('| Metric | Count |')
    w('|---|---:|')
    w(f'| raylib {base_version} RLAPI functions | {len(rl)} |')
    w(f'| Declared in v2d `include/raylib.h` | {len(v2d)} |')
    w(f'| Implemented with matching signature | {len(shared)} |')
    w(f'| — exact signature including parameter names | {len(exact)} |')
    w(f'| — identical types, parameter names differ | {len(param_names)} |')
    w(f'| — type mismatch | {len(mismatched)} |')
    w(f'| Absent | {len(absent)} |')
    w(f'| v2d superset helpers (not in raylib baseline) | {len(superset)} |')
    w(f'| `include/v2d.h` extension functions | {len(ext)} |')
    w(f'| Total documented public functions (`raylib.h` + `v2d.h`) | '
      f'{len(set(v2d) | set(ext))} |')
    total = len(rl)
    pct = 100.0 * len(shared) / total if total else 0.0
    w('')
    w(f'Coverage of all raylib {base_version} functions: **{len(shared)}/{total} '
      f'({pct:.1f}%)**.')
    w('')
    w('## Coverage by category')
    w('')
    w('| Category | Baseline | Implemented | Absent | Coverage |')
    w('|---|---:|---:|---:|---:|')
    for name in sorted(cats):
        c = cats[name]
        impl = c['exact'] + c['param'] + c['mismatch']
        cov = 100.0 * impl / c['total'] if c['total'] else 0.0
        w(f'| {name} | {c["total"]} | {impl} | {c["absent"]} | {cov:.1f}% |')
    w('')
    if prev_text:
        w(f'## Baseline delta: raylib {prev_version} → {base_version}')
        w('')
        w('| Change | Count | Functions |')
        w('|---|---:|---|')
        w(f'| New in {base_version} | {len(new_in_base)} | '
          + ('`' + '`, `'.join(new_in_base) + '`' if new_in_base else '—') + ' |')
        w(f'| Removed in {base_version} | {len(removed_in_base)} | '
          + ('`' + '`, `'.join(removed_in_base) + '`' if removed_in_base else '—') + ' |')
        w(f'| Signature changed | {len(changed_in_base)} | '
          + ('`' + '`, `'.join(changed_in_base) + '`' if changed_in_base else '—') + ' |')
        new_impl = [n for n in new_in_base if n in v2d]
        w(f'| New functions already implemented in v2d | {len(new_impl)} | '
          + ('`' + '`, `'.join(new_impl) + '`' if new_impl else '—') + ' |')
        w('')
    w('## Types (structs/typedefs)')
    w('')
    w(f'- Shared 2D types/typedefs with matching names: **{len(shared_types)}**')
    w(f'- Baseline types absent in v2d (**{len(absent_types)}**, mostly 3D/shader/mouse/VR): '
      + ('`' + '`, `'.join(absent_types) + '`' if absent_types else '—'))
    w('')
    w(f'## Absent functions ({len(absent)})')
    w('')
    w('These are the implementation backlog; each row is one baseline function with its')
    w('exact raylib signature. Moving one to "Implemented" means declaring and implementing')
    w('it with that signature and regenerating this ledger.')
    w('')
    for cat in sorted({ledger_category(n, sections.get(n, '')) for n in absent}):
        names = [n for n in absent if ledger_category(n, sections.get(n, '')) == cat]
        w(f'### {cat} ({len(names)})')
        w('')
        w('| Function | raylib signature |')
        w('|---|---|')
        for n in names:
            ret, args = rl[n]
            w(f'| `{n}` | `{esc(signature(ret, n, args))}` |')
        w('')
    w(f'## Implemented functions ({len(shared)})')
    w('')
    w('| Function | v2d signature | Match |')
    w('|---|---|---|')
    for n in shared:
        ret, args = v2d[n]
        note = 'exact'
        if match[n] == 'param-names':
            rret, rargs = rl[n]
            note = f'types equal; baseline params: `{esc(signature(rret, n, rargs))}`'
        elif match[n] == 'types-differ':
            rret, rargs = rl[n]
            note = f'**type mismatch** — baseline: `{esc(signature(rret, n, rargs))}`'
        w(f'| `{n}` | `{esc(signature(ret, n, args))}` | {esc(note)} |')
    w('')
    if superset:
        w(f'## v2d superset helpers ({len(superset)}) — not in raylib {base_version}')
        w('')
        w('| Function | v2d signature |')
        w('|---|---|')
        for n in superset:
            ret, args = v2d[n]
            w(f'| `{n}` | `{esc(signature(ret, n, args))}` |')
        w('')
    w(f'## v2d native extensions ({len(ext)}) — not part of raylib')
    w('')
    w('| Function | v2d.h signature |')
    w('|---|---|')
    for n in sorted(ext):
        ret, args = ext[n]
        w(f'| `{n}` | `{esc(signature(ret, n, args))}` |')
    w('')
    return '\n'.join(out) + '\n', (len(rl), len(shared), len(absent), len(param_names), len(mismatched))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--check', action='store_true', help='fail if the ledger file is stale')
    ap.add_argument('--baseline', default=DEFAULT_BASELINE)
    ap.add_argument('--previous', default=DEFAULT_PREVIOUS)
    ap.add_argument('--out', default=DEFAULT_OUT)
    args = ap.parse_args()

    text, counts = build_ledger(ROOT, args.baseline, args.previous)
    out_path = args.out if os.path.isabs(args.out) else os.path.join(ROOT, args.out)
    if args.check:
        if not os.path.exists(out_path):
            print(f'check compat ledger: {args.out} is missing; run tools/gen_compat_ledger.py',
                  file=sys.stderr)
            return 1
        old = open(out_path).read()
        if old != text:
            print(f'check compat ledger: {args.out} is stale; run tools/gen_compat_ledger.py',
                  file=sys.stderr)
            return 1
    else:
        os.makedirs(os.path.dirname(out_path), exist_ok=True)
        open(out_path, 'w').write(text)
    total, shared, absent, param, mismatch = counts
    print(f'compat ledger: ok ({total} baseline, {shared} implemented '
          f'[{param} param-name-only, {mismatch} type mismatch], {absent} absent)')
    return 0


if __name__ == '__main__':
    sys.exit(main())
