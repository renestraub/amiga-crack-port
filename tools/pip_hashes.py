#!/usr/bin/env python3
"""Write the sha256 hashes of the pinned Python packages into tools/requirements.txt (code review 2026-12-26 L11).

pip installs the file with --require-hashes (port/scripts/web.sh), so a package file replaced on PyPI is refused.
Per package `name==version` the hashes of its files for CPython PYTHON (the wheels of every platform: the Macs, the
Linux CI on x86_64 and arm64) and of its source archive, from PyPI's JSON API. Comments and the order stay; old hash
lines are replaced. After a version bump in the file: run this, then `make converted` and `make check-assets`.

    .buildtools/venv/bin/python -I tools/pip_hashes.py        (or any python3)
"""
import json, os, re, sys, urllib.request

PYTHON = 'cp313'   # the CI's Python (.github/workflows: setup-python 3.13, python:3.13-bookworm) and the Mac's venv
REQ = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'requirements.txt')

def hashes(name, version):
    with urllib.request.urlopen(f'https://pypi.org/pypi/{name}/{version}/json', timeout=30) as r:
        files = json.load(r)['urls']
    keep = [f for f in files if f['packagetype'] == 'sdist' or f'-{PYTHON}-{PYTHON}-' in f['filename']]
    if not any(f['packagetype'] == 'bdist_wheel' for f in keep):
        sys.exit(f'{name}=={version}: no {PYTHON} wheel on PyPI')
    return sorted(f['digests']['sha256'] for f in keep)

def main():
    out = []
    for line in open(REQ, encoding='utf-8').read().splitlines():
        s = line.strip()
        if s.startswith('--hash=') or s == '\\':
            continue   # an old hash line: made again below
        m = re.match(r'^([A-Za-z0-9_.-]+)==([^\s\\]+)', s)
        if not m:
            out.append(line)
            continue
        name, version = m.groups()
        hs = hashes(name, version)
        out.append(f'{name}=={version} \\')
        out += [f'    --hash=sha256:{h}' + (' \\' if i < len(hs) - 1 else '') for i, h in enumerate(hs)]
        print(f'{name}=={version}: {len(hs)} files')
    with open(REQ, 'w', encoding='utf-8') as f:
        f.write('\n'.join(out) + '\n')

if __name__ == '__main__':
    main()
