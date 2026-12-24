---
description: >-
  Read a CSV file into a csvreader DataFrame: how column types are inferred,
  which cells become nulls, delimiters, headers, uneven rows, type overrides
  and errors.
---

# Reading CSV

`CSVReader::read()` loads a whole file into a `DataFrame`:

```cpp
#include <csvreader/csvreader.hpp>

auto df = CSVReader::read("trades.csv");
if (!df) {
    std::cerr << df.error().message << '\n';
    return 1;
}
std::cout << *df << '\n';
```

It returns `std::expected<DataFrame, Error>`, so check it before using it. The
examples on these pages use this file:

```text title="trades.csv"
id,symbol,price,qty,side,venue,note
1,AAPL,189.5,100,true,XNAS,filled
2,MSFT,415.25,50,false,XNYS,partial fill
3,AAPL,,200,true,XNAS,"cancelled, resubmitted"
4,NVDA,875.1,10,true,ARCX,filled
5,AAPL,191.0,75,false,BATS,NA
6,TSLA,172.8,300,true,IEXG,filled
```

## Column types

Every column gets one of four types, worked out from all of its cells:

| Type | Cells that fit | C++ type |
|---|---|---|
| `Bool` | `true`, `True`, `TRUE`, `false`, `False`, `FALSE` | `bool` |
| `Int64` | whole numbers in the `int64` range, with an optional `+` or `-` | `std::int64_t` |
| `Double` | decimals and scientific notation such as `1.5e-3` | `double` |
| `String` | anything else | `std::string` |

A column takes the narrowest type every cell fits. A column of whole numbers
with one decimal becomes `Double`; a number mixed with text or a bool becomes
`String`. `0` and `1` are numbers, not bools. A column with only nulls is
`String`.

Leading and trailing spaces are ignored when a cell is matched against a type,
but a `String` cell keeps them.

```cpp
for (auto type : df->dtypes()) std::cout << CSVReader::dtype_name(type) << ' ';
// int64 string double int64 bool string string
```

## Nulls

A cell is null when, after trimming spaces, it exactly matches one of the null
tokens. The defaults are:

```text
""  "NA"  "N/A"  "NaN"  "nan"  "null"  "NULL"
```

So an empty cell is null. Nulls don't affect a column's type, and statistics
skip them. In the file above, `price` has one null and `note` has one (`NA`).

Pass your own list to change them. An empty list means no cell is ever null:

```cpp
CSVReader::ReadOptions options;
options.null_tokens = {"", "-"};
auto df = CSVReader::read("trades.csv", options);
```

!!! note "Not-a-number and infinity"
    `nan` and `inf` are never parsed as doubles. `NaN` and `nan` are null by
    default; with other null tokens they are text.

## Options

`ReadOptions` has these fields; any you leave out keep their default.

| Field | Default | Meaning |
|---|---|---|
| `delimiter` | `','` | `,` `;` `\t` or `\|`; anything else is an `UnsupportedDelimiter` error |
| `has_header` | `true` | `false` names the columns `0`, `1`, `2` and so on |
| `null_tokens` | see [Nulls](#nulls) | Cells that become nulls |
| `dtypes` | empty | Force a column's type, by name |
| `ragged` | `RaggedRows::Error` | What to do with rows that have the wrong number of fields |
| `infer_rows` | `0` | Ignored: types are always worked out from every row |

```cpp
CSVReader::ReadOptions options;
options.delimiter = ';';
options.has_header = false;
auto df = CSVReader::read("export.csv", options);
```

## Forcing a type

`dtypes` sets a column's type instead of inferring it. Use it to keep IDs or
postcodes as text, or to make sure a column is numeric:

```cpp
CSVReader::ReadOptions options;
options.dtypes = {{"id", CSVReader::DType::String}};
auto df = CSVReader::read("trades.csv", options);
```

Any non-null cell can be read as `String`. If a cell doesn't fit a forced
numeric or bool type, `read()` fails with `TypeMismatch` and names the column
and row:

```text
column 'symbol', row 0: 'AAPL' does not fit the requested type
```

A name in `dtypes` that isn't a column is an `UnknownColumn` error.

## Headers and column names

The first record is the header unless `has_header` is `false`. Names are kept
as written, with two fixes so every column can be looked up:

- An empty name becomes `Unnamed: 3`, using the column's position.
- A repeated name gets a suffix: `x`, `x.1`, `x.2`.

A UTF-8 byte order mark at the start of the file is skipped.

## Uneven rows

By default, a row with more or fewer fields than the header is an error:

```text
row 1 has 1 fields, expected 2
```

With `RaggedRows::PadWithNull`, short rows are padded with nulls. Long rows are
still an error, because there is no column to put the extra fields in.

```cpp
CSVReader::ReadOptions options;
options.ragged = CSVReader::RaggedRows::PadWithNull;
```

```text
   a   b
0  1   2
1  3  NA
2  4   5
```

## Quoting and line endings

csvreader follows [RFC 4180](https://www.rfc-editor.org/rfc/rfc4180) and
accepts the common variations:

- Fields in double quotes can hold the delimiter, line breaks and quotes; a
  quote inside one is written twice (`""`).
- Records end at `\n`, `\r\n` or `\r`, and you can mix them in one file.
- Blank lines are skipped.
- A quote that is never closed runs to the end of the file.

## Errors

When `read()` fails, `Error` tells you why:

```cpp
auto df = CSVReader::read("trades.csv");
if (!df) {
    const auto& e = df.error();
    std::cerr << e.message;
    if (e.row) std::cerr << " (data row " << *e.row << ')';
    std::cerr << '\n';
}
```

| `Error::Kind` | When |
|---|---|
| `FileNotFound` | The file can't be opened |
| `EmptyFile` | The file has no records at all |
| `UnsupportedDelimiter` | `delimiter` isn't one of `,` `;` `\t` `\|` |
| `RaggedRow` | A row has the wrong number of fields |
| `UnknownColumn` | `dtypes` names a column that doesn't exist |
| `TypeMismatch` | A cell doesn't fit a type forced by `dtypes` |

`row` counts data rows from 0, not counting the header.

## Big files

`read()` loads the file into memory once and parses it in a single pass. A
column read as numbers that later turns into text is read a second time, so
mostly numeric files are fastest. Peak memory is about three times the file
size; see the [benchmarks](benchmarks.md).

For files that don't fit in memory, `CSVParser` in `<csvreader/parser.hpp>`
reads one row at a time instead:

```cpp
CSVReader::CSVParser<','> parser("trades.csv");
long total = 0;
while (auto row = parser.read_row()) {
    auto qty = row->as<int>(3);
    if (qty) total += *qty;
}
```
