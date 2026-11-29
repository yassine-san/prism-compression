#!/usr/bin/env python3
"""Local reproducible fixture generation and end-to-end CLI benchmarks.
Compression libraries are used ONLY to produce already-compressed test inputs.
"""
import os, sys, subprocess, time, json, hashlib, random, struct, gzip, zipfile, pathlib, statistics
ROOT = pathlib.Path(__file__).resolve().parent
D = ROOT / 'data'
R = ROOT / 'results'
D.mkdir(exist_ok=True)
R.mkdir(exist_ok=True)

def sha(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for b in iter(lambda: f.read(1024 * 1024), b''):
            h.update(b)
    return h.hexdigest()

def fixtures():
    n = 2 * 1024 * 1024

    def save(name, b):
        (D / name).write_bytes(b)
    # Existing local text and source; no internet or research retrieval.
    texts = []
    for p in sorted(pathlib.Path('/usr/share/common-licenses').glob('*')):
        if p.is_file():
            texts.append(p.read_bytes())
    save('plain_text.txt', b'\n'.join(texts))
    import sysconfig
    sources = []
    for p in sorted(pathlib.Path(sysconfig.get_path('stdlib')).glob('*.py')):
        sources.append(p.read_bytes())
    save('source_code.py', b'\n'.join(sources))
    save('executable.bin', pathlib.Path('/usr/bin/python3').resolve().read_bytes())
    save('repetitive.bin', b'ABCD0123456789xyz' * (n // 16))
    save('constant.bin', b'\xa7' * n)
    save('os_random.bin', os.urandom(n))
    rng = random.Random(20261129)
    save('pseudorandom.bin', rng.randbytes(n))
    save('quadratic_u32.bin', b''.join((struct.pack('<I', i * i + 17 * i + 91 & 4294967295) for i in range(n // 4))))
    # Interleaved records with counters, slow channels and flags, no format hints to codec.
    save('structured.bin', b''.join((struct.pack('<IIII', i, i // 100, i * i & 65535, i % 4) for i in range(n // 16))))
    # Byte bitplanes are affine Boolean functions of 8-bit positions, random parameters per tile.
    arr = bytearray()
    for block in range(n // 256):
        masks = [rng.randrange(256) for _ in range(8)]
        bias = rng.randrange(256)
        arr.extend((sum((((i & m).bit_count() & 1 ^ bias >> b & 1) << b for b, m in enumerate(masks))) for i in range(256)))
    save('hidden_boolean.bin', arr)
    # Near-quadratic words: sparse disturbances force exact correction handling.
    vals = bytearray((D / 'quadratic_u32.bin').read_bytes())
    for i in range(0, len(vals), 4096):
        vals[i] ^= 127
    save('near_quadratic.bin', vals)
    raw = (D / 'source_code.py').read_bytes()
    save('previously_compressed.gz', gzip.compress(raw, mtime=0))
    with zipfile.ZipFile(D / 'archive.zip', 'w', compression=zipfile.ZIP_DEFLATED) as z:
        z.writestr('source.py', raw)
        z.writestr('text.txt', (D / 'plain_text.txt').read_bytes())
    from PIL import Image
    im = Image.new('RGB', (1024, 1024))
    im.putdata([((x + y) % 256, x // 4 % 256, y // 4 % 256) for y in range(1024) for x in range(1024)])
    im.save(D / 'image.jpg', quality=90)
    subprocess.run(['ffmpeg', '-hide_banner', '-loglevel', 'error', '-y', '-f', 'lavfi', '-i', 'testsrc2=size=640x360:rate=25', '-t', '8', '-c:v', 'mpeg4', '-q:v', '4', str(D / 'video.mp4')], check=True)
    manifest = [{'name': p.name, 'size': p.stat().st_size, 'sha256': sha(p)} for p in sorted(D.iterdir()) if p.is_file()]
    (R / 'fixtures.json').write_text(json.dumps(manifest, indent=2))

def run(cmd, tag):
    p = subprocess.run([str(ROOT / 'measure')] + list(map(str, cmd)), capture_output=True, text=True)
    if p.returncode:
        raise RuntimeError(p.stderr)
    return json.loads(p.stdout)

def block_info(path):
    out = []
    with open(path, 'rb') as f:
        f.read(8)
        offset = 0
        while True:
            n, p, h = struct.unpack('<III', f.read(12))
            if n == 0:
                break
            mode = f.read(1)[0]
            f.seek(p - 1, 1)
            out.append({'offset': offset, 'original': n, 'payload': p, 'mode': mode, 'saving_vs_raw_body': n + 1 - p})
            offset += n
    return out

def benchmark(profiles, repeats=3, label='bench'):
    rows = []
    for p in sorted(D.iterdir()):
        if not p.is_file():
            continue
        for profile in profiles:
            exe = ROOT / ('frontier' if profile in ['orbit', 'odd', 'constraint', 'direct', 'transpose'] else 'alternatives' if profile in ['subset', 'span', 'tree', 'sort'] else 'prism_experimental')
            compressed = R / 'trial.prsm'
            restored = R / 'trial.out'
            enc = []
            dec = []
            for rep in range(repeats):
                enc.append(run([exe, 'c', p, compressed, profile], 'c'))
                dec.append(run([exe, 'd', compressed, restored], 'd'))
            digest = sha(p)
            actual = sha(restored)
            assert digest == actual, (p, profile)

            def summary(ms):
                z = {k: statistics.median((m[k] for m in ms)) for k in ms[0]}
                z['MB_s'] = p.stat().st_size / 1000000.0 / z['wall_s']
                return z
            row = {'file': p.name, 'profile': profile, 'original': p.stat().st_size, 'compressed': compressed.stat().st_size, 'ratio': p.stat().st_size / compressed.stat().st_size, 'encode': summary(enc), 'decode': summary(dec), 'sha256': digest, 'restored_sha256': actual, 'verified': True, 'blocks': block_info(compressed), 'runs': {'encode': enc, 'decode': dec}}
            rows.append(row)
            print(p.name, profile, row['compressed'], round(row['ratio'], 3), round(row['encode']['MB_s'], 2), round(row['decode']['MB_s'], 2), flush=True)
            (R / (label + '.json')).write_text(json.dumps(rows, indent=2))
    for p in [R / 'trial.prsm', R / 'trial.out', R / 'time.tmp']:
        p.unlink(missing_ok=True)
if __name__ == '__main__':
    if sys.argv[1] == 'generate':
        fixtures()
    else:
        benchmark(sys.argv[2].split(','), int(sys.argv[3]) if len(sys.argv) > 3 else 3, sys.argv[1])
