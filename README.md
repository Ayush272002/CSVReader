<div align="center">

# csvreader

</div>

<p align="center"><img src="docs/banner.svg" alt="csvreader" width="760"></p>

A header-only C++23 library that reads a CSV file into a typed, columnar
DataFrame. Every column gets a type from its values, empty cells become nulls,
and you can filter, summarise and write the data back out.

Full docs: [csvreader.ayushacharjya.com](https://csvreader.ayushacharjya.com/)

## Install

Header-only. You need CMake 3.25+ and GCC 14+ or Clang 21+.

```cmake
include(FetchContent)
FetchContent_Declare(csvreader
    GIT_REPOSITORY https://github.com/Ayush272002/CSVReader.git
    GIT_TAG v1.0.0)
FetchContent_MakeAvailable(csvreader)

target_link_libraries(your_target PRIVATE csvreader::csvreader)
```

Or install it and use `find_package(csvreader CONFIG REQUIRED)`; see
[Install](https://csvreader.ayushacharjya.com/install/).

## Quick start

```cpp
#include <csvreader/csvreader.hpp>

using namespace CSVReader;
using namespace std::string_literals;

auto df = read("trades.csv");
if (!df) return 1;

std::cout << *df << '\n' << df->describe() << '\n';

auto aapl = df->filter(col("symbol").cmp_eq("AAPL"s) && col("price").cmp_gt(190.0));
auto mean = df->get<double>("price")->mean();
```

## Benchmarks

Reading a 1 GB file and taking the mean of one column, on an Apple M4 Pro:

| Library | Time | Peak memory |
|---|---:|---:|
| **csvreader** | **3.5 s** | **3.0 GB** |
| hosseinmoein DataFrame | 4.5 s | 5.6 GB |
| rapidcsv | 24.6 s | 4.8 GB |

csvreader is the fastest of the libraries tested that build a whole table.
Libraries that stream rows without keeping them are faster still; the
[benchmarks page](https://csvreader.ayushacharjya.com/benchmarks/) has every
result and how to reproduce them.

## Building from source

You need Ninja and [uv](https://docs.astral.sh/uv/) for Conan as well.

```sh
uv sync
cmake --workflow --preset debug
```

Other presets: `release`, `relwithdebinfo`, `asan`, `ubsan`, `coverage`,
`valgrind` and `bench`. Formatting runs through
[prek](https://github.com/j178/prek): `uvx prek run --all-files`.

## Licence

[Apache-2.0](LICENSE)
