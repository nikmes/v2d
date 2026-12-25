#!/usr/bin/env python3
"""Compare v2d's public header with a raylib header (e.g. raylib 6.2) and report coverage."""
import re
import sys


def clean(t):
    t = re.sub(r'/\*.*?\*/', '', t, flags=re.S)
    t = re.sub(r'//[^\n]*', '', t)
    t = re.sub(r'^\s*#.*$', '', t, flags=re.M)
    t = re.sub(r'extern\s+"C"\s*\{', '', t)
    t = t.replace('{', ' ').replace('}', ' ')
    return t


def functions(text, api_macro=None):
    t = clean(text)
    names = []
    for stmt in t.split(';'):
        s = ' '.join(stmt.split())
        if '(' not in s or s.startswith('typedef'):
            continue
        if api_macro and api_macro not in s:
            continue
        m = re.match(r'^(?:extern\s+"C"\s+)?(?:[A-Za-z_][\w]*\s+|\*\s*)+([A-Za-z_]\w*)\s*\(', s)
        if m:
            names.append(m.group(1))
    return names


def category(name):
    if any(k in name for k in ('Model', 'Mesh', 'Material', 'Shader', 'Camera3D', 'Billboard',
                               'Cube', 'Sphere', 'Capsule', 'Cylinder', 'Plane', 'RayCollision',
                               'GetRay', 'WorldToScreen', 'ScreenToWorld', 'VrStereo',
                               'Automation', 'UpdateCamera', 'DrawGrid', 'DrawBoundingBox',
                               'DrawRay', 'DrawLine3D', 'DrawTriangle3D', 'DrawPoint3D',
                               'GenMesh', 'LoadModel', 'DrawCapsule', 'DrawCylinder')):
        return '3D / shaders / VR'
    if 'AudioStream' in name or 'SoundAlias' in name or 'UpdateSound' in name or \
       'Processor' in name or name.startswith('Wave') or name.startswith('ExportWave') or \
       'WaveSamples' in name:
        return 'Audio streams / wave editing / aliases'
    if any(k in name for k in ('Mouse', 'Gesture', 'Cursor', 'Clipboard', 'Dropped',
                               'OpenURL', 'GamepadMappings', 'Vibration', 'CharPressed',
                               'KeyName', 'IsKeyPressedRepeat', 'Monitor', 'WindowHandle',
                               'WindowPosition', 'WindowScaleDPI', 'SetWindowPosition',
                               'SetWindowSize', 'SetWindowIcon', 'SetWindowMonitor',
                               'SetWindowMinSize', 'SetWindowMaxSize', 'SetWindowOpacity',
                               'SetWindowFocused', 'SetWindowTitle', 'RestoreWindow',
                               'MaximizeWindow', 'MinimizeWindow', 'ToggleBorderless',
                               'EventWaiting', 'SwapScreenBuffer', 'ApplicationDirectory')):
        return 'Desktop/mouse/window-manager APIs'
    if any(k in name for k in ('Text', 'FontData', 'LoadFontFromImage', 'Glyph', 'ImageText')) or \
       'ImageDrawText' in name:
        return 'Font-data / text-in-image helpers'
    if any(k in name for k in ('ImageRaw', 'ImageAnim', 'ImageBlur', 'ImageKernel',
                               'ImageDither', 'Compress', 'Decompress', 'Base64',
                               'ComputeCRC', 'ComputeMD5', 'ComputeSHA')):
        return 'Image animations / heavy filters / hashing'
    return 'Other 2D helpers / file-system extras'


def main():
    if len(sys.argv) < 2:
        print('usage: audit_raylib.py path/to/raylib.h [--names]', file=sys.stderr)
        return 2
    up = functions(open(sys.argv[1]).read(), 'RLAPI')
    ours = functions(open('include/raylib.h').read())
    up_set, our_set = set(up), set(ours)
    missing = sorted(up_set - our_set)
    extra = sorted(our_set - up_set)
    print(f'raylib functions: {len(up_set)}')
    print(f'v2d raylib functions: {len(our_set)}')
    print(f'shared: {len(up_set & our_set)}')
    print(f'v2d superset (not in raylib): {len(extra)}: {" ".join(extra)}')
    print(f'missing: {len(missing)}')
    groups = {}
    for n in missing:
        groups.setdefault(category(n), []).append(n)
    for g in sorted(groups):
        print(f'  {g}: {len(groups[g])}')
        if '--names' in sys.argv:
            print('    ' + ' '.join(groups[g]))
    return 0


if __name__ == '__main__':
    sys.exit(main())
