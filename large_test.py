#!/usr/bin/env python3
from bench import ROOT, R, run, sha
import subprocess, json, pathlib
p = ROOT / 'large_quadratic.bin'
c = ROOT / 'large_quadratic.prsm'
d = ROOT / 'large_restored.bin'
subprocess.run([ROOT / 'generate_large', p], check=True)
e = run([ROOT / 'prism_experimental', 'c', p, c, 'fast'], 'large-c')
r = run([ROOT / 'prism_experimental', 'd', c, d], 'large-d')
a, b = (sha(p), sha(d))
assert a == b
for z in (e, r):
    z['MB_s'] = p.stat().st_size / 1000000.0 / z['wall_s']
result = {'description': 'Synthetic uint32 little-endian sequence x_i = i*i + 17*i + 91 mod 2^32; intentionally highly structured, not a representative file', 'original': p.stat().st_size, 'compressed': c.stat().st_size, 'ratio': p.stat().st_size / c.stat().st_size, 'encode': e, 'decode': r, 'sha256': a, 'restored_sha256': b, 'verified': a == b, 'repeats': 1}
(R / 'large.json').write_text(json.dumps(result, indent=2))
print(json.dumps(result), flush=True)
p.unlink()
d.unlink()
