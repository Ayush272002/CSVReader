---
description: >-
  csvreader is a fast, header-only C++23 library that reads CSV files into a
  typed, columnar DataFrame. Filter, summarise and write the data back out
  with a pandas-like API. Use it with CMake find_package or FetchContent.
---

# csvreader { .visually-hidden }

![csvreader](banner.svg){ width="760" }

A header-only C++23 library that reads a CSV file into a typed, columnar
DataFrame. Every column gets a type from its values, empty cells become nulls,
and you can filter, summarise and write the data back out.

```cpp
#include <csvreader/csvreader.hpp>

auto df = CSVReader::read("trades.csv");
if (!df) return 1;
std::cout << *df << '\n' << df->describe() << '\n';
```

```text
   id  symbol   price  qty   side  venue                    note
0   1    AAPL   189.5  100   true   XNAS                  filled
1   2    MSFT  415.25   50  false   XNYS            partial fill
2   3    AAPL      NA  200   true   XNAS  cancelled, resubmitted
3   4    NVDA   875.1   10   true   ARCX                  filled
4   5    AAPL   191.0   75  false   BATS                      NA
5   6    TSLA   172.8  300   true   IEXG                  filled
```

## Why csvreader

- **Typed columns.** Each column is `int64`, `double`, `bool` or `string`,
  worked out from every cell, with nulls tracked separately.
- **No exceptions for bad input.** `read()` returns `std::expected`, and the
  error says what went wrong and on which row.
- **Fast.** The fastest of the libraries tested that build a whole table, with
  the lowest peak memory. See the [benchmarks](benchmarks.md).
- **Familiar.** `head`, `tail`, `select`, `filter`, `describe` and `info`
  behave like their pandas namesakes.
- **Header-only.** Nothing to build or link. GCC 14+ and Clang 21+.

## Next

- [Install](install.md) with `find_package` or `FetchContent`.
- [Reading CSV](reading.md) covers types, nulls, delimiters and errors.
- [Filtering](filtering.md) shows how to pick out rows.
- The [reference](reference.md) lists every type and function.
