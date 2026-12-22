"""Generate deterministic benchmark CSV files.

Each row is a trade-like record: id, symbol, price (about 5% empty), qty,
side ("true"/"false"), venue and a free-text note. The note is the last column
and is sometimes quoted with embedded commas or doubled quotes, so parsers are
exercised on real quoting without breaking readers that ignore quotes.

Usage: python benchmark/generate_data.py [--sizes 10MB,100MB,1GB] [--out DIR]
"""

import argparse
import random
from pathlib import Path

SYMBOLS = ["AAPL", "MSFT", "GOOG", "AMZN", "NVDA", "META", "TSLA", "JPM", "V", "XOM"]
VENUES = ["XNAS", "XNYS", "ARCX", "BATS", "IEXG"]
NOTES = [
    "filled",
    "partial fill",
    "cancelled, resubmitted",
    'client said "urgent"',
    "",
    "manual entry, desk 4",
    "auto",
    'routed via "smart", split 3 ways',
]
HEADER = "id,symbol,price,qty,side,venue,note\n"
UNITS = {"KB": 1024, "MB": 1024**2, "GB": 1024**3}


def parse_size(text: str) -> int:
    for unit, factor in UNITS.items():
        if text.upper().endswith(unit):
            return int(float(text[: -len(unit)]) * factor)
    return int(text)


def field(text: str) -> str:
    if any(c in text for c in ',"\n\r'):
        return '"' + text.replace('"', '""') + '"'
    return text


def generate(path: Path, target_bytes: int, seed: int) -> None:
    rnd = random.Random(seed)
    written = 0
    row_id = 0
    with path.open("w", newline="", buffering=1 << 20) as out:
        out.write(HEADER)
        written += len(HEADER)
        batch = []
        while written < target_bytes:
            price = "" if rnd.random() < 0.05 else f"{rnd.uniform(1.0, 1000.0):.4f}"
            row = (
                f"{row_id},{rnd.choice(SYMBOLS)},{price},{rnd.randint(1, 100_000)},"
                f"{'true' if rnd.random() < 0.5 else 'false'},{rnd.choice(VENUES)},"
                f"{field(rnd.choice(NOTES))}\n"
            )
            batch.append(row)
            written += len(row)
            row_id += 1
            if len(batch) >= 10_000:
                out.write("".join(batch))
                batch.clear()
        out.write("".join(batch))
    print(f"{path}: {written / 1024**2:.1f} MB, {row_id} rows")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--sizes", default="10MB,100MB")
    parser.add_argument("--out", default=str(Path(__file__).parent / "data"))
    parser.add_argument("--seed", type=int, default=42)
    parser.add_argument("--force", action="store_true", help="regenerate existing files")
    args = parser.parse_args()

    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    for size in args.sizes.split(","):
        path = out / f"trades_{size}.csv"
        if path.exists() and not args.force:
            print(f"{path}: exists, skipping")
            continue
        generate(path, parse_size(size), args.seed)


if __name__ == "__main__":
    main()
