#!/usr/bin/env python3
"""Reproducible single-threaded CLI benchmark on Linux; no third-party Python packages."""
import argparse
import csv
import gzip
import hashlib
import json
import pathlib
import platform
import random
import shutil
import statistics
import struct
import subprocess
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[1]


def sha256(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def generate(directory, size):
    directory.mkdir(parents=True, exist_ok=True)
    rng = random.Random(497)
    fixtures = {
        'constant.bin': b'\xa7' * size,
        'random.bin': rng.randbytes(size),
        'periodic.bin': (b'ABCD0123456789xyz' * ((size + 15) // 16))[:size],
        'quadratic.bin': b''.join(struct.pack('<I', (i*i + 17*i + 91) & 0xffffffff)
                                  for i in range(size // 4)),
        'records.bin': b''.join(struct.pack('<IIII', i, i//100, i*i & 65535, i % 4)
                                for i in range(size // 16)),
    }
    text = b''.join(p.read_bytes() for p in sorted((ROOT / 'src').glob('*.cpp')))
    fixtures['source.txt'] = text
    fixtures['compressed.gz'] = gzip.compress(fixtures['records.bin'], mtime=0)
    for name, data in fixtures.items():
        (directory / name).write_bytes(data)


def run(command, output=None):
    command = [str(x) for x in command]
    # The measure helper prints its JSON to stdout. Use a separate file for
    # codec output by invoking a small shell wrapper only when necessary.
    if output:
        child = ['/bin/sh', '-c', 'exec "$@" > "$0"', str(output), *command]
    else:
        child = command
    result = subprocess.run([str(ROOT / 'measure'), *child],
                            capture_output=True, text=True, check=True)
    return json.loads(result.stdout)


def configurations(source, packed, restored):
    for engine, prefix in [('prism_baseline', 'baseline'), ('prism_experimental', 'prism')]:
        exe = ROOT / engine
        for profile in ['fast', 'full', 'numeric', 'surface']:
            yield prefix + '-' + profile, [exe, 'c', source, packed, profile], [exe, 'd', packed, restored], False
    for name, profiles in [('alternatives', ['subset', 'span', 'tree', 'sort']),
                           ('frontier', ['orbit', 'odd', 'constraint', 'direct', 'transpose'])]:
        exe = ROOT / name
        for profile in profiles:
            yield profile, [exe, 'c', source, packed, profile], [exe, 'd', packed, restored], False
    for name, enc, dec in [
        ('gzip-6', ['gzip', '-n', '-6', '-c'], ['gzip', '-d', '-c']),
        ('zstd-3', ['zstd', '-q', '-T1', '-3', '-c'], ['zstd', '-q', '-d', '-c']),
        ('lz4-1', ['lz4', '-q', '-1', '-c'], ['lz4', '-q', '-d', '-c']),
        ('xz-6', ['xz', '-T1', '-6', '-c'], ['xz', '-T1', '-d', '-c']),
    ]:
        yield name, [shutil.which(enc[0]), *enc[1:], source], [shutil.which(dec[0]), *dec[1:], packed], True


def write_csv(path, rows):
    with path.open('w', newline='', encoding='utf-8') as stream:
        writer = csv.DictWriter(stream, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--input', type=pathlib.Path, required=True)
    parser.add_argument('--output', type=pathlib.Path, required=True)
    parser.add_argument('--generate', action='store_true')
    parser.add_argument('--size', type=int, default=1048576)
    parser.add_argument('--repeats', type=int, default=3)
    parser.add_argument('--profiles', default='all', help='Comma-separated names or all')
    args = parser.parse_args()
    if args.repeats < 1 or args.size < 16:
        parser.error('positive repeats and size >= 16 required')
    source_dir, output_dir = args.input.resolve(), args.output.resolve()
    if source_dir == output_dir or source_dir in output_dir.parents:
        parser.error('output must be outside input directory')
    if args.generate:
        generate(source_dir, args.size)
    output_dir.mkdir(parents=True, exist_ok=True)
    files = sorted(p for p in source_dir.rglob('*') if p.is_file() and p.stat().st_size)
    if not files:
        parser.error('no nonempty input files')
    for codec in ['gzip', 'zstd', 'lz4', 'xz']:
        if not shutil.which(codec):
            parser.error('missing compressor: ' + codec)
    manifest = [{'file': str(p.relative_to(source_dir)), 'bytes': p.stat().st_size,
                 'sha256': sha256(p)} for p in files]
    (output_dir / 'inputs.json').write_text(json.dumps(manifest, indent=2))
    environment = {'platform': platform.platform(), 'python': platform.python_version(),
                   'cpu': pathlib.Path('/proc/cpuinfo').read_text().split('model name', 1)[-1].splitlines()[0].strip(': \t'),
                   'commit': subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=ROOT, text=True).strip(),
                   'versions': {c: subprocess.check_output([c, '--version'], text=True, stderr=subprocess.STDOUT).splitlines()[0] for c in ['g++', 'gzip', 'zstd', 'lz4', 'xz']},
                   'repeats': args.repeats}
    (output_dir / 'environment.json').write_text(json.dumps(environment, indent=2))
    rows, summary = [], []
    selected = None if args.profiles == 'all' else set(args.profiles.split(','))
    with tempfile.TemporaryDirectory() as tmp:
        packed, restored = pathlib.Path(tmp) / 'packed', pathlib.Path(tmp) / 'restored'
        for source, entry in zip(files, manifest):
            for name, enc, dec, redirected in configurations(source, packed, restored):
                if selected is not None and name not in selected:
                    continue
                group = []
                for repetition in range(1, args.repeats + 1):
                    packed.unlink(missing_ok=True)
                    restored.unlink(missing_ok=True)
                    e = run(enc, packed if redirected else None)
                    d = run(dec, restored if redirected else None)
                    actual = sha256(restored)
                    if actual != entry['sha256']:
                        raise RuntimeError(f'SHA-256 mismatch: {source} / {name}')
                    size = entry['bytes']
                    row = {'file': entry['file'], 'codec': name, 'run': repetition,
                           'original_bytes': size, 'compressed_bytes': packed.stat().st_size,
                           'reduction_pct': 100 * (1 - packed.stat().st_size / size),
                           'encode_MB_s': size / 1e6 / e['wall_s'], 'decode_MB_s': size / 1e6 / d['wall_s'],
                           'encode_wall_s': e['wall_s'], 'decode_wall_s': d['wall_s'],
                           'encode_cpu_s': e['user_s'] + e['system_s'], 'decode_cpu_s': d['user_s'] + d['system_s'],
                           'encode_peak_RSS_KiB': e['peak_rss_kib'], 'decode_peak_RSS_KiB': d['peak_rss_kib'],
                           'original_sha256': entry['sha256'], 'restored_sha256': actual, 'verified': True}
                    rows.append(row)
                    group.append(row)
                aggregate = {'file': entry['file'], 'codec': name, 'runs': len(group)}
                for metric in ['compressed_bytes', 'reduction_pct', 'encode_MB_s', 'decode_MB_s', 'encode_wall_s', 'decode_wall_s', 'encode_cpu_s', 'decode_cpu_s', 'encode_peak_RSS_KiB', 'decode_peak_RSS_KiB']:
                    values = [r[metric] for r in group]
                    for label, value in [('median', statistics.median(values)), ('min', min(values)), ('max', max(values)), ('stdev', statistics.pstdev(values))]:
                        aggregate[metric + '_' + label] = value
                summary.append(aggregate)
                print(entry['file'], name, f"{aggregate['reduction_pct_median']:.3f}%", flush=True)
    if not rows:
        parser.error('no matching profiles')
    write_csv(output_dir / 'runs.csv', rows)
    write_csv(output_dir / 'summary.csv', summary)
    lines = ['# Reproducible benchmark', '', '| Input | Codec | Reduction | Encode MB/s | Decode MB/s |', '|---|---|---:|---:|---:|']
    for r in summary:
        lines.append(f"| {r['file']} | {r['codec']} | {r['reduction_pct_median']:.3f}% | {r['encode_MB_s_median']:.2f} | {r['decode_MB_s_median']:.2f} |")
    lines += ['', 'All completed round trips passed SHA-256 verification. Timing includes CLI startup and file I/O.']
    (output_dir / 'REPORT.md').write_text('\n'.join(lines) + '\n')


if __name__ == '__main__':
    main()