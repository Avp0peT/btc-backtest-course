"""Matched-load Release benchmark; Python standard library only."""
import argparse
import csv
import json
import pathlib
import platform
import re
import subprocess
import tempfile
import time
from statistics import median


def fixture(path, n, alternating):
    with path.open('w', newline='', encoding='ascii') as f:
        writer = csv.writer(f, lineterminator='\n')
        writer.writerow(('open_time_ms', 'open', 'high', 'low', 'close'))
        for i in range(n):
            close = 1001 + (i % 2 == 0) if alternating else 1000
            writer.writerow((i * 900000, 1000, close, 1000, close))


def measure(exe, fixture_path, output):
    start = time.perf_counter_ns()
    result = subprocess.run([exe, '--timings', fixture_path, output,
                             '5', '20', '10000', '0', '0'],
                            text=True, capture_output=True, check=True)
    wall = (time.perf_counter_ns() - start) / 1000
    m = re.fullmatch(r'timing_us load_validate=(\d+) simulation_csv=(\d+)\s*', result.stderr)
    if not m:
        raise ValueError(f'Unexpected timing output: {result.stderr!r}')
    return int(m[1]), int(m[2]), wall


def summarize(v):
    return {k: round(x/1000, 3) for k, x in
            [('min', min(v)), ('median', median(v)), ('max', max(v))]}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=pathlib.Path)
    parser.add_argument('--rows', type=int, default=100_000)
    parser.add_argument('--repeats', type=int, default=7)
    parser.add_argument('--tmpdir', type=pathlib.Path,
                        help='Existing directory to hold fresh benchmark files')
    args = parser.parse_args()
    if not 22 <= args.rows <= 1_000_000 or not 3 <= args.repeats <= 31:
        parser.error('requires 22–1000000 rows and 3–31 repetitions')
    exe = args.executable.resolve()
    names = ['flat', 'alternating']
    with tempfile.TemporaryDirectory(dir=args.tmpdir) as tmp:
        p = pathlib.Path(tmp)
        paths = {name: p/f'{name}.csv' for name in names}
        for name in names:
            fixture(paths[name], args.rows, name == 'alternating')
        assert len({f.stat().st_size for f in paths.values()}) == 1
        samples = {name: [] for name in names}
        counts = {}
        for rep in range(args.repeats + 1):  # rep 0 warms input page cache, excluded
            for name in (names if rep % 2 == 0 else names[::-1]):
                output = p/f'{name}-{rep}'
                times = measure(exe, paths[name], output)
                if rep == 0:
                    rows = {}
                    for report in ('trades', 'equity'):
                        with (output/f'{report}.csv').open('rb') as f:
                            rows[report] = sum(1 for _ in f) - 1
                    expected_trades = 1 if name == 'flat' else 2 * (args.rows-21) + 1
                    if rows != {'trades': expected_trades, 'equity': args.rows-21}:
                        raise ValueError(f'{name}: wrong output counts: {rows}')
                    counts[name] = rows | {'report_bytes': sum(f.stat().st_size for f in output.iterdir())}
                else:
                    samples[name].append(times)
                # Exclude cleanup and do not accumulate large round-to-round output.
                for f in output.iterdir():
                    f.unlink()
                output.rmdir()
        phases = ('load_validate', 'simulation_csv', 'process_wall')
        data = {name: counts[name] | {
            'milliseconds': {phase: summarize([s[i] for s in samples[name]])
                             for i, phase in enumerate(phases)},
            'raw_microseconds': samples[name],
        } for name in names}
        print(json.dumps({'system': platform.platform(), 'python': platform.python_version(),
                          'rows': args.rows, 'repeats': args.repeats,
                          'input_bytes_each': paths['flat'].stat().st_size,
                          'phase_order': phases, 'cases': data}, indent=2))


if __name__ == '__main__':
    main()
