---
description: >-
  Filter the rows of a csvreader DataFrame with typed column comparisons,
  combine them with and, or and not, or pass your own function.
---

# Filtering

`filter()` returns a new frame with the rows a condition is true for. Build
the condition from a column and a comparison:

```cpp
using namespace CSVReader;
using namespace std::string_literals;

auto big_aapl = df->filter(col("symbol").cmp_eq("AAPL"s) && col("qty").cmp_ge(100));
```

```text
   id  symbol  price  qty  side  venue                    note
0   1    AAPL  189.5  100  true   XNAS                  filled
1   3    AAPL     NA  200  true   XNAS  cancelled, resubmitted
```

The result keeps every column and its type. Rows stay in their original order.

## Picking a column

| Function | Picks the column |
|---|---|
| `col("price")` | By name |
| `col_idx(2)` | By position, counting from 0 |
| `col_ct<"price">()` | By a name fixed at compile time |

If two columns share a name, `col()` uses the first. A name or position that
doesn't exist matches no rows rather than failing.

## Comparisons

| Method | True when the cell is |
|---|---|
| `cmp_eq(v)` | equal to `v` |
| `cmp_ne(v)` | not equal to `v` |
| `cmp_lt(v)` | less than `v` |
| `cmp_le(v)` | less than or equal to `v` |
| `cmp_gt(v)` | greater than `v` |
| `cmp_ge(v)` | greater than or equal to `v` |

`v` can be any integer type, `float`, `double` or `std::string`. Use the `s`
suffix for string literals: `cmp_eq("AAPL"s)`.

## Combining conditions

`&&`, `||` and `!` combine conditions, and brackets group them:

```cpp
df->filter(col("symbol").cmp_eq("AAPL"s) || col("symbol").cmp_eq("NVDA"s));
df->filter(!(col("side").cmp_eq("true"s)) && col("price").cmp_lt(200.0));
```

A condition is an ordinary value of type `RowPredicate`, so you can store one
and reuse it:

```cpp
RowPredicate large = col("qty").cmp_ge(100);
auto a = df->filter(large);
auto b = df->filter(large && col("venue").cmp_eq("XNAS"s));
```

## How values are compared

A comparison works as if the cell were written out as text and then read as
the type of `v`. In practice:

- **Match the column's type.** `price` is a `double` column, so compare it with
  `200.0`, not `200`. The text `189.5` isn't a whole number, so
  `col("price").cmp_gt(200)` never matches.
- **Integers against doubles work.** `col("qty").cmp_gt(60.5)` compares `int64`
  values as doubles.
- **Bools are `"true"` and `"false"`.** Compare a bool column with
  `cmp_eq("true"s)`.
- **Anything can be compared as a string.** `col("id").cmp_eq("3"s)` matches the
  row whose `id` is `3`.
- **Text that doesn't parse never matches.** Comparing `symbol` with a number
  is false for every row.

!!! warning "Nulls never match"
    A null cell makes every comparison false, so `!` makes it true. On the
    example file, `!col("price").cmp_gt(200.0)` keeps the row with no price
    as well as the three cheaper ones.

## Your own function

`filter()` also takes any function that receives a `RowView` and returns
something that converts to `bool`:

```cpp
auto round_lots = df->filter([](const RowView& row) {
    auto qty = row.get_by_name<int>("qty");
    return qty && *qty % 100 == 0;
});
```

The row's cells are text, written the same way the frame prints them. Nulls
are cells with no value, which `get<T>()` reports as an error. `RowView` has:

| Method | Returns |
|---|---|
| `raw(i)` | Cell `i` as a `std::string_view`, without a bounds check |
| `get<T>(i)` | Cell `i` parsed as `T`, as `std::expected<T, std::string>` |
| `get_by_name<T>("qty")` | The same, looked up by column name |
| `try_get<T>(i)` | Cell `i` as `std::optional<T>` |
| `size()` | Number of cells |

Functions and comparisons can be mixed with `&&`, `||` and `!`.

## Speed

A condition built only from `col()`, `col_idx()` and `col_ct<>()` comparisons
and `&&`, `||`, `!` runs directly on the typed columns, without turning rows
into text. A condition that includes a function of your own goes row by row,
which is about 15 times slower:

| File | Comparisons only | With a function |
|---|---:|---:|
| 10 MB | 1.2 ms | 22.5 ms |
| 100 MB | 15.3 ms | 223.9 ms |
| 1 GB | 154 ms | 2,249 ms |

Both give the same rows. `is_structured()` tells you which path a condition
takes:

```cpp
col("qty").cmp_ge(100).is_structured();                         // true
RowPredicate([](const RowView&) { return true; }).is_structured();  // false
```
