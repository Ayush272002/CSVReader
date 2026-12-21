# CSVReader

Fast, type-safe CSV reader and columnar DataFrame for C++23. Header-only.

## Using it

With CMake `FetchContent`:

```cmake
include(FetchContent)
FetchContent_Declare(csvreader
    GIT_REPOSITORY https://github.com/Ayush272002/CSVReader.git
    GIT_TAG main)
FetchContent_MakeAvailable(csvreader)

target_link_libraries(your_target PRIVATE csvreader::csvreader)
```

Or install it and use `find_package(csvreader CONFIG REQUIRED)`.

```cpp
#include <csvreader/csvreader.hpp>

auto df = CSVReader::read("data.csv");
if (!df) return 1;
std::cout << *df << '\n' << df->describe() << '\n';
```

## Building and testing

Requirements: CMake 3.25+, Ninja, a C++23 compiler (GCC 14, Clang 18+ or Apple
Clang 16+), and [uv](https://docs.astral.sh/uv/) for Conan.

```sh
uv sync                                # installs Conan and prek into .venv
cmake --workflow --preset debug        # configure, build and test
```

| Preset           | What it does                                    |
|------------------|-------------------------------------------------|
| `debug`          | Debug build, warnings as errors                 |
| `release`        | Optimised build                                 |
| `relwithdebinfo` | Optimised build with debug info                 |
| `asan`           | AddressSanitizer + UndefinedBehaviorSanitizer   |
| `ubsan`          | UndefinedBehaviorSanitizer only                 |
| `coverage`       | Coverage instrumentation (llvm-cov / gcov)      |
| `valgrind`       | Optimised build without sanitizers for Valgrind |

Every preset works as `cmake --workflow --preset <name>`, or step by step with
`cmake --preset`, `cmake --build --preset` and `ctest --preset`.

Formatting and file hygiene run through [prek](https://github.com/j178/prek):

```sh
uvx prek install                       # run the hooks on every commit
uvx prek run --all-files
```
