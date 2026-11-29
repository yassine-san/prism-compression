#!/usr/bin/env python3
import pathlib, subprocess, tempfile, random, hashlib, sys, json
root = pathlib.Path(__file__).resolve().parent
exe = pathlib.Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else root / 'frontier'
rng = random.Random(497)
passed = 0
with tempfile.TemporaryDirectory() as td:
    t = pathlib.Path(td)
    a = t / 'a'
    b = t / 'b'
    c = t / 'c'
    for n in [0, 1, 2, 3, 7, 8, 15, 16, 31, 32, 63, 64, 127, 128, 129, 255, 256, 257, 511, 512, 513, 1023, 4095, 65535, 65536, 65537, 131073]:
        for kind in range(7):
            data = rng.randbytes(n) if kind == 0 else bytes([43]) * n if kind == 1 else bytes((i * i + 5 * i & 255 for i in range(n))) if kind == 2 else bytes((i % 256 for i in range(n))) if kind == 3 else bytes((i // 7 % 128 for i in range(n))) if kind == 4 else bytes((rng.randrange(2 if kind == 5 else 16) for _ in range(n)))
            a.write_bytes(data)
            for profile in ['orbit', 'odd', 'constraint', 'direct', 'transpose']:
                subprocess.run([exe, 'c', a, b, profile], check=True, stdout=subprocess.DEVNULL)
                subprocess.run([exe, 'd', b, c], check=True, stdout=subprocess.DEVNULL)
                assert hashlib.sha256(data).digest() == hashlib.sha256(c.read_bytes()).digest(), (n, kind, profile)
                passed += 1
    # Truncation, bit damage and trailing junk must fail for this selected fixture.
    a.write_bytes(bytes([41]) * 768)
    subprocess.run([exe, 'c', a, b, 'constraint'], check=True)
    valid = b.read_bytes()
    bad = 0
    mutations = [valid[:k] for k in range(len(valid))] + [valid + b'x']
    for i in range(len(valid)):
        x = bytearray(valid)
        x[i] ^= 128
        mutations.append(x)
    for x in mutations:
        b.write_bytes(x)
        r = subprocess.run([exe, 'd', b, c], capture_output=True)
        assert r.returncode != 0, 'accepted damaged fixture'
        bad += 1
print(json.dumps({'roundtrip_cases': passed, 'rejected_damage_cases': bad, 'sha256_all_equal': True}))
