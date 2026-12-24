---
description: >-
  Work with a csvreader DataFrame: shape, columns, typed column access,
  nulls, statistics, head, tail, select, describe, info and printing.
---

# Working with data

A `DataFrame` is a list of named columns of equal length. Each column is a
`Column<T>` holding `std::int64_t`, `double`, `bool` or `std::string` values,
plus a flag per row saying whether it is null.

## Shape and columns

```cpp
auto [rows, cols] = df->shape();   // 6, 7
df->num_rows();                    // 6
df->columns();                     // {"id", "symbol", "price", ...}
df->dtypes();                      // {Int64, String, Double, ...}
df->contains("price");             // true
df->empty();                       // false: true when there are no rows or columns
```

## Getting a column

`get<T>()` returns a typed column, or `nullptr` if there is no column with that
name or it holds another type:

```cpp
const auto* price = df->get<double>("price");
if (!price) return 1;

price->size();        // 6
price->null_count();  // 1
price->count();       // 5 non-null values
(*price)[0];          // std::optional<double>{189.5}
(*price)[2];          // std::nullopt
price->is_null(2);    // true
```

When you don't know the type, `column()` returns a pointer to the
`AnyColumn`, a `std::variant` of the four column types:

```cpp
const CSVReader::AnyColumn* any = df->column("price");
std::visit([](const auto& c) { std::cout << c.name() << ' ' << c.count() << '\n'; }, *any);
```

`cell_text()` gives any cell as text, the same way the frame prints it:

```cpp
CSVReader::cell_text(*df->column("price"), 0);  // "189.5"
CSVReader::cell_text(*df->column("price"), 2);  // std::nullopt
```

## Values without nulls

`values()` is a lazy view of the non-null values, so it works with ranges and
range-for:

```cpp
for (double p : price->values()) std::cout << p << '\n';

bool any_big = std::ranges::any_of(price->values(), [](double p) { return p > 400; });
```

`data()` is the raw contiguous buffer, one slot per row. Null slots hold a
default value, so check `is_null()` when you use it. Bool columns store
`std::uint8_t`.

## Statistics

Numeric columns have the common statistics built in. Each skips nulls and
returns `std::nullopt` when there is no data:

```cpp
price->mean();   // 368.73
price->std();    // sample standard deviation
price->min();    // 172.8
price->max();    // 875.1

const auto* qty = df->get<std::int64_t>("qty");
qty->sum();      // 735
```

`CSVReader::stats` has more, and works on columns or on any range of numbers,
including ranges of `std::optional`:

```cpp
namespace stats = CSVReader::stats;

stats::median(*qty);           // 87.5
stats::quantile(*qty, 0.9);    // linear interpolation, like pandas and numpy
stats::variance(*qty);         // ddof = 1 by default
stats::std_dev(*qty, 0);       // population standard deviation

std::vector<int> v{3, 1, 2};
stats::mean(v);                // 2.0
```

`int64` sums are added exactly in 128 bits. `sum()` throws
`std::overflow_error` if the total doesn't fit in `int64`; `mean()` never
throws.

Every column also has `unique()` and `value_counts()`:

```cpp
const auto* symbol = df->get<std::string>("symbol");
symbol->unique();        // {"AAPL", "MSFT", "NVDA", "TSLA"}, in first-seen order
symbol->value_counts();  // {{"AAPL", 3}, {"MSFT", 1}, ...}, most frequent first
```

## Rows and columns

```cpp
df->head();     // first 5 rows
df->head(2);    // first 2 rows
df->tail(3);    // last 3 rows

auto prices = df->select({"symbol", "price"});
```

`select()` returns `std::expected<DataFrame, Error>`. It fails with
`UnknownColumn` for a missing name and `InvalidArgument` for a name listed
twice. It accepts a braced list or any range of strings.

To pick rows by value, see [Filtering](filtering.md).

## Printing

`operator<<` prints the frame as an aligned table, like pandas:

```text
   id  symbol   price  qty   side  venue                    note
0   1    AAPL   189.5  100   true   XNAS                  filled
1   2    MSFT  415.25   50  false   XNYS            partial fill
2   3    AAPL      NA  200   true   XNAS  cancelled, resubmitted
```

Long frames show the first and last rows and wide frames the first and last
columns. `to_string()` takes `DisplayOptions` to change the limits:

```cpp
CSVReader::DisplayOptions options;
options.max_rows = 4;
options.truncated_rows = 2;
std::cout << df->select({"id", "symbol"})->to_string(options);
```

```text
      id  symbol
0      1    AAPL
...  ...     ...
5      6    TSLA

[6 rows x 2 columns]
```

| Field | Default | Meaning |
|---|---|---|
| `max_rows` | `60` | More rows than this are cut; `0` means no limit |
| `truncated_rows` | `10` | Rows shown when cut, half from each end |
| `max_columns` | `20` | More columns than this are cut; `0` means no limit |
| `max_colwidth` | `50` | Longer cells end in `...`; `0` means no limit |
| `null_text` | `"NA"` | Shown for nulls |

## describe and info

`describe()` returns a new frame of statistics for each numeric column:

```text
   statistic                  id               price                 qty
0      count                 6.0                 5.0                 6.0
1       mean                 3.5  368.72999999999996               122.5
2        std  1.8708286933869707   300.2809509442782  107.87724505195709
3        min                 1.0               172.8                10.0
4        25%                2.25               189.5               56.25
5        50%                 3.5               191.0                87.5
6        75%                4.75              415.25               175.0
7        max                 6.0               875.1               300.0
```

If no column is numeric, it describes all of them instead, with `count`,
`unique`, `top` (the most frequent value) and `freq`.

`info()` summarises the frame:

```text
CSVReader::DataFrame
Rows: 6, Columns: 7
#  Column  Non-Null Count  Dtype
-  ------  --------------  ------
0  id      6 non-null      int64
1  symbol  6 non-null      string
2  price   5 non-null      double
3  qty     6 non-null      int64
4  side    6 non-null      bool
5  venue   6 non-null      string
6  note    5 non-null      string
dtypes: bool(1), double(1), int64(2), string(3)
memory usage: 724 bytes
```

`memory_usage()` returns that last number in bytes.

## Building a frame yourself

A frame can also be built from columns. Use `std::optional` for nulls:

```cpp
using namespace CSVReader;

DataFrame cities({
    Column<std::string>("city", std::vector<std::string>{"Leeds", "York"}),
    Column<std::int64_t>("pop", std::vector<std::optional<std::int64_t>>{812000, std::nullopt}),
});
```

```text
    city     pop
0  Leeds  812000
1   York      NA
```

The constructor throws `std::invalid_argument` if the columns differ in length
or two share a name. A column can also be filled with `push_back()` and
`push_null()`.

!!! note "Temporary frames"
    On a temporary frame, such as `df->describe().column("price")`, `column()`
    and `get()` move the column out and return a `std::optional` instead of a
    pointer, so nothing can point into a frame that no longer exists.
