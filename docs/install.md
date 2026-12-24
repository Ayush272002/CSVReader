---
description: >-
  Add csvreader to a CMake project with FetchContent or find_package. It is
  header-only and needs a C++23 compiler: GCC 14 or Clang 21 or newer.
---

# Install

csvreader is header-only, so there is nothing to build. You need CMake 3.25 or
newer and a C++23 compiler: GCC 14+ or Clang 21+.

Either way you link the `csvreader::csvreader` target, which adds the include
path and turns on C++23.

=== "FetchContent"

    CMake downloads csvreader while it configures your project:

    ```cmake
    include(FetchContent)
    FetchContent_Declare(csvreader
        GIT_REPOSITORY https://github.com/Ayush272002/CSVReader.git
        GIT_TAG v1.0.0)
    FetchContent_MakeAvailable(csvreader)

    target_link_libraries(your_target PRIVATE csvreader::csvreader)
    ```

    Tests, examples and the install rules are switched off automatically when
    csvreader is not the top-level project.

=== "find_package"

    Install csvreader once, then find it like any other package:

    ```sh
    git clone https://github.com/Ayush272002/CSVReader.git
    cd CSVReader
    cmake -S . -B build -DCSVREADER_BUILD_TESTS=OFF -DCSVREADER_BUILD_EXAMPLES=OFF
    cmake --install build --prefix ~/.local
    ```

    ```cmake
    find_package(csvreader CONFIG REQUIRED)
    target_link_libraries(your_target PRIVATE csvreader::csvreader)
    ```

    Pass `-DCMAKE_PREFIX_PATH=~/.local` when configuring your project if CMake
    does not find it.

=== "Copy the headers"

    Copy `include/csvreader/` into your project and compile with `-std=c++23`.
    The one generated header, `csvreader/version.hpp`, needs CMake; leave out
    `#include <csvreader/csvreader.hpp>` and include the headers you use, such
    as `<csvreader/dataframe.hpp>`, instead.

## Check it works

```cpp
#include <csvreader/csvreader.hpp>
#include <iostream>

int main() {
    std::cout << "csvreader " << CSVREADER_VERSION << '\n';
}
```

## Headers

`<csvreader/csvreader.hpp>` includes everything. Each part also has its own
header:

| Header | What it has |
|---|---|
| `dataframe.hpp` | `read()`, `DataFrame`, the option structs and `Error` |
| `column.hpp` | `Column<T>`, `AnyColumn`, `cell_text()` |
| `row.hpp` | `col()`, `col_idx()`, `col_ct<>()`, `RowPredicate`, `RowView` |
| `stats.hpp` | `CSVReader::stats`: sum, mean, median, quantile, variance |
| `parser.hpp` | `CSVParser`, a streaming row reader, and `parse_field()` |
| `utils.hpp` | `DType`, the default null tokens and the type-detection helpers |
| `version.hpp` | `CSVREADER_VERSION` and its major, minor and patch parts |

## Building from source

To run the tests or benchmarks you also need Ninja and
[uv](https://docs.astral.sh/uv/), which installs Conan for the test
dependencies:

```sh
uv sync
cmake --workflow --preset debug
```

| Preset | What it does |
|---|---|
| `debug` | Debug build, warnings as errors |
| `release` | Optimised build |
| `relwithdebinfo` | Optimised build with debug info |
| `asan` | AddressSanitizer and UndefinedBehaviorSanitizer |
| `ubsan` | UndefinedBehaviorSanitizer only |
| `coverage` | Coverage instrumentation |
| `valgrind` | Optimised build without sanitizers, for Valgrind |
| `bench` | The [benchmarks](benchmarks.md) against other CSV libraries |
