---
description: >-
  Write a csvreader DataFrame back out as CSV, to a file or a string, with
  your own delimiter, null text and line endings.
---

# Writing CSV

`to_csv()` writes a frame to a file, and `to_csv_string()` returns the same
text as a string:

```cpp
auto written = df->to_csv("out.csv");
if (!written) std::cerr << written.error().message << '\n';

auto text = df->select({"symbol", "price"})->head(3).to_csv_string();
std::cout << *text;
```

```text
symbol,price
AAPL,189.5
MSFT,415.25
AAPL,
```

Both return `std::expected`. `to_csv()` fails with `WriteFailed` if the file
can't be opened or written, and either one fails with `InvalidArgument` for a
bad option.

## Options

| Field | Default | Meaning |
|---|---|---|
| `delimiter` | `','` | Any character except `"`, `\r` and `\n` |
| `header` | `true` | Write the column names first |
| `null_text` | `""` | Written for nulls |
| `line_terminator` | `"\n"` | `"\n"`, `"\r\n"` or `"\r"` |

```cpp
CSVReader::WriteOptions options;
options.delimiter = ';';
options.null_text = "NA";
options.line_terminator = "\r\n";
auto written = df->to_csv("out.csv", options);
```

## What gets written

- A field is quoted only when it holds the delimiter, a quote, `\r` or `\n`.
  Quotes inside it are doubled.
- Every line ends with the line terminator, including the last.
- Integers are written in full, and bools as `true` and `false`.
- Doubles use the shortest text that reads back as exactly the same value, and
  whole numbers keep a `.0` (`191.0`) so they read back as doubles.

## Reading it back

Reading the file back with the original types as `dtypes` overrides gives the
same frame, with two exceptions:

- A string cell that equals a null token, such as `""` or `"NA"`, comes back as
  a null.
- `inf`, `-inf` and `nan` are written as that text, which doesn't read back as
  a double.
