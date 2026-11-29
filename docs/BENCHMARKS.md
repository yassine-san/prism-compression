# Benchmark methodology

The CSV files in `results/` contain archived Linux measurements, including original and compressed sizes, throughput, CPU time, peak RSS and SHA-256 verification. Two font fixture identifiers are shortened for presentation. Third-party input assets are not redistributed; matching the historical measurements requires the original fixtures. Synthetic correctness tests generate their own deterministic inputs. The Python benchmark generator requires Python, Pillow and FFmpeg; the codecs themselves do not.

Windows measurements use the native `measure_win.exe` helper; peak commit and Linux RSS are different metrics and should not be directly equated. The PowerShell harness accepts user-supplied files and reports per-run metrics and SHA-256 verification. Published Windows examples are single-run observations, not guarantees.

The quadratic fixture is intentionally highly structured. High byte entropy alone does not prove incompressibility. Results on stored ZIP entries do not establish an advantage on Deflate streams. In the tested Deflate archive, Prism Fast selected raw storage for every block.

## Limitations

Independent blocks do not exploit cross-block dependencies. Fixed-width residuals are sensitive to outliers. Exhaustive selection is expensive. The file checksum is intended for accidental corruption detection, not authentication. Decoder hardening and atomic output handling are outside the validated scope.

## Reproduction on Linux

Install GCC, Make, Python 3.11+, gzip, zstd, lz4 and xz-utils. Then run:

```sh
make -j2
python3 scripts/benchmark.py --generate --input ci-input --output ci-results/synthetic --repeats 3
```

For the public Canterbury Corpus, CI checks out the mirror https://github.com/nabcouwer/cantrbry at commit `110a81a54fd74b66c74ce836e44d8ca70ed346ea`. It copies only the eleven canonical files and checks their sizes against the official inventory at https://corpus.canterbury.ac.nz/descriptions/. For local reproduction, copy those same eleven files into `ci-corpus`, then run:

```sh
python3 scripts/benchmark.py --input ci-corpus --output ci-results/canterbury --repeats 3
```

The mirror revision is pinned and recorded. File sizes match the official inventory; byte-for-byte identity with the original archive has not been independently established. Fixture content hashes and tool versions are included with each run. Timings include process launch and file I/O; file cache state is uncontrolled. Comparisons use explicit single-threaded settings where applicable, not equivalent compression-effort levels. Gzip represents the Deflate codec with gzip framing, not a ZIP container. XZ uses LZMA2. Shared CI runners vary in hardware and load; compare results within a run rather than treating throughput as a fixed hardware guarantee. Reported minimum, maximum, median and population standard deviation are descriptive statistics for three runs, not confidence intervals.
