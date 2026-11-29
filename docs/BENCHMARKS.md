# Benchmark methodology

The CSV files in `results/` contain archived Linux measurements, including original and compressed sizes, throughput, CPU time, peak RSS and SHA-256 verification. Two font fixture identifiers are shortened for presentation. Third-party input assets are not redistributed; matching the historical measurements requires the original fixtures. Synthetic correctness tests generate their own deterministic inputs. The Python benchmark generator requires Python, Pillow and FFmpeg; the codecs themselves do not.

Windows measurements use the native `measure_win.exe` helper; peak commit and Linux RSS are different metrics and should not be directly equated. The PowerShell harness accepts user-supplied files and reports per-run metrics and SHA-256 verification. Published Windows examples are single-run observations, not guarantees.

The quadratic fixture is intentionally highly structured. High byte entropy alone does not prove incompressibility. Results on stored ZIP entries do not establish an advantage on Deflate streams. In the tested Deflate archive, Prism Fast selected raw storage for every block.

## Limitations

Independent blocks do not exploit cross-block dependencies. Fixed-width residuals are sensitive to outliers. Exhaustive selection is expensive. The file checksum is intended for accidental corruption detection, not authentication. Decoder hardening and atomic output handling are outside the validated scope.
