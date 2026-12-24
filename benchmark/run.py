"""Build and run the CSV benchmarks and print a Markdown results table.

Steps: generate the datasets (if missing), build with the `bench` preset, time
every library with Google Benchmark, measure each library's peak memory in its
own process, check that every library computed the same mean, and write
benchmark/results/results.md and results.json.

Usage: python benchmark/run.py [--sizes 10MB,100MB] [--no-build]
"""

import argparse
import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BENCH_DIR = ROOT / "cmake-build-bench" / "benchmark"
DATA_DIR = ROOT / "benchmark" / "data"
RESULTS_DIR = ROOT / "benchmark" / "results"
LIBRARIES = ["csvreader", "rapidcsv", "csv-parser", "fast-cpp-csv-parser", "hosseinmoein-dataframe"]


def run(cmd: list[str], **kwargs) -> subprocess.CompletedProcess:
    print("+", " ".join(cmd), flush=True)
    return subprocess.run(cmd, check=True, **kwargs)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--sizes", default="10MB,100MB")
    parser.add_argument("--no-build", action="store_true")
    args = parser.parse_args()
    sizes = args.sizes.split(",")

    run([sys.executable, str(ROOT / "benchmark" / "generate_data.py"), "--sizes", args.sizes])
    if not args.no_build:
        run(["cmake", "--workflow", "--preset", "bench"], cwd=ROOT)

    RESULTS_DIR.mkdir(parents=True, exist_ok=True)
    timing_file = RESULTS_DIR / "timings.json"
    size_filter = "|".join(sizes)
    run([
        str(BENCH_DIR / "csvreader_bench"),
        f"--benchmark_filter=(read_mean_price|filter)/({size_filter})/",
        f"--benchmark_out={timing_file}",
        "--benchmark_out_format=json",
    ])
    timings = {b["name"]: b for b in json.loads(timing_file.read_text())["benchmarks"]}

    rows = []
    ok = True
    for size in sizes:
        path = DATA_DIR / f"trades_{size}.csv"
        means = {}
        for lib in LIBRARIES:
            proc = subprocess.run(
                [str(BENCH_DIR / "csvreader_peak_memory"), lib, str(path)],
                capture_output=True, text=True,
            )
            result = json.loads(proc.stdout) if proc.stdout.strip() else {"error": proc.stderr}
            timing = timings.get(f"read_mean_price/{size}/{lib}/iterations:3/real_time") or \
                timings.get(f"read_mean_price/{size}/{lib}/real_time", {})
            if "error" in result:
                ok = False
                rows.append((size, lib, None, None, None, result["error"]))
                continue
            means[lib] = result["mean"]
            ms = timing.get("real_time")
            mb_per_s = timing.get("bytes_per_second", 0) / 1024**2
            rows.append((size, lib, ms, mb_per_s, result["peak_bytes"] / 1024**2, None))
        if means and max(means.values()) - min(means.values()) > 1e-6 * abs(next(iter(means.values()))):
            ok = False
            print(f"MEAN MISMATCH for {size}: {means}", file=sys.stderr)

    lines = [
        "| Dataset | Library | Read + mean (ms) | Throughput (MB/s) | Peak memory (MB) |",
        "|---|---|---:|---:|---:|",
    ]
    for size, lib, ms, mbs, peak, error in rows:
        if error:
            lines.append(f"| {size} | {lib} | error: {error.strip()[:60]} | | |")
        else:
            lines.append(f"| {size} | {lib} | {ms:.1f} | {mbs:.0f} | {peak:.0f} |")
    lines += [
        "",
        "| Dataset | Filter (price > 500 && symbol == AAPL) | Time (ms) | Rows kept |",
        "|---|---|---:|---:|",
    ]
    for size in sizes:
        for kind in ("typed", "row_by_row"):
            matches = [b for name, b in timings.items() if name.startswith(f"filter/{size}/{kind}/")]
            if matches:
                b = matches[0]
                lines.append(f"| {size} | {kind.replace('_', ' ')} | {b['real_time']:.1f} | {b['rows_kept']:.0f} |")
    table = "\n".join(lines)
    (RESULTS_DIR / "results.md").write_text(table + "\n")
    (RESULTS_DIR / "results.json").write_text(json.dumps(rows, indent=2) + "\n")
    print()
    print(table)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
