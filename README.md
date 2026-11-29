# Prism

[![Build and benchmark](https://github.com/yassine-san/prism-compression/actions/workflows/benchmark.yml/badge.svg)](https://github.com/yassine-san/prism-compression/actions/workflows/benchmark.yml)

Experimental lossless compression engine written in C++17. Prism evaluates reversible representations of arbitrary binary streams under bounded memory, with raw-block fallback when encoding does not reduce size. No external compression libraries are required by the codecs.

## Architecture

- **Prism:** modular prediction, bitplane parity models and exact polynomial reconstruction.
- **Alternatives:** combinatorial subset ranking, binary subspace coordinates, recursive Boolean factorization and multiset permutation ranking.
- **Frontier:** word symmetry, modular transformations, additive constraints and transposition.
- Independent 64 KiB blocks, explicit framing and per-block checksums.
- SHA-256 round-trip validation and throughput measurement utilities.

## Quick start

Build on Linux with GCC or Clang and C++17:

```sh
make
./prism_experimental c input.bin output.prsm fast
./prism_experimental d output.prsm restored.bin
python3 test.py ./prism_experimental
python3 test_alternatives.py
python3 test_frontier.py
```

For Windows x64, cross-build with MinGW-w64 using `bash build-windows.sh` from a Linux build environment. Run the generated executables on Windows:

```powershell
.\prism_experimental.exe c input.bin output.prsm fast
.\prism_experimental.exe d output.prsm restored.bin
.\Benchmark-Prism.ps1 -InputPath input.bin -Codec all -Repetitions 3
```

See [format specification](docs/SPECIFICATION.md) and [benchmark notes](docs/BENCHMARKS.md).

## Reproducible benchmarks

The [GitHub Actions workflow](https://github.com/yassine-san/prism-compression/actions/workflows/benchmark.yml) builds the codecs and runs correctness tests and Linux benchmarks against gzip-6, Zstandard-3, LZ4-1 and XZ-6. Each completed run publishes raw measurements, summary statistics, input SHA-256 hashes and toolchain metadata as downloadable artifacts. See the workflow run status before treating any result as validated.

## Historical measurements

Native Windows measurements, Intel Core i7 laptop. Throughput uses decimal MB/s. Single runs, not controlled multi-run averages.

| Input | Profile | Size reduction | Encode MB/s | Decode MB/s |
|---|---|---:|---:|---:|
| 454.50 MB MP4 | Fast | 0.057% | 149.5 | 443.3 |
| 235.46 MB PCM WAV | Direct | 1.16% | 40.92 | 385.06 |
| 202.27 MB Deflate ZIP | Fast | -0.0198% | 164.52 | 424.80 |

All three round trips passed SHA-256 verification. Standard ZIP reduced the PCM input by 14.10%, outperforming the tested Prism profiles. A deliberately structured 4 GB quadratic sequence compressed to 1,647,992 bytes; this synthetic result is not representative of arbitrary files.

## Scope

Prism is experimental software, not a production archiver. Arbitrary binary inputs are supported; size reduction is not guaranteed. High-entropy inputs can expand slightly due to framing. General superiority over established compressors and historical novelty have not been established. Keep independent backups of valuable data.
