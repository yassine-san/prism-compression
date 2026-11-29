#!/usr/bin/env python3
import bench, json, collections, math, pathlib, hashlib
bench.D = bench.ROOT / 'real_data'
profiles = ['full', 'fast', 'subset', 'span', 'tree', 'sort', 'orbit', 'odd', 'constraint']
bench.benchmark(profiles, 3, 'real_final')
summary = []
for p in sorted(bench.D.iterdir()):
    b = p.read_bytes()
    n = len(b)
    counts = collections.Counter(b)
    entropy = -sum((c / n * math.log2(c / n) for c in counts.values()))
    matches = sum((a == b for a, b in zip(b, b[1:])))
    summary.append({'file': p.name, 'size': n, 'empirical_byte_entropy_bits': entropy, 'adjacent_equal_fraction': matches / (n - 1), 'sha256': hashlib.sha256(b).hexdigest(), 'note': 'Empirical byte entropy is a descriptive statistic, not proof of incompressibility or algorithmic randomness.'})
(bench.R / 'real_diagnostics.json').write_text(json.dumps(summary, indent=2))
