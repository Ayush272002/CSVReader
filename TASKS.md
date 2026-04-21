# CSVReader — Task Tracker

Goal: a pandas-equivalent CSV library in C++, targeting a v1 release.

---

## Done

- [x] `CSVParser` — template class with configurable delimiter and header toggle
  - `read_row()` → `std::optional<CSVRow>`
  - `parse_row<Ts...>()` → `std::expected<std::tuple<Ts...>, std::string>`
  - `split_line()` — quoted fields, escaped quotes
  - `headers()` — column name access
- [x] `CSVRow` — raw row container (`operator[]`, `as<T>()`, `raw_fields()`, `size()`)
- [x] `RowView` — header-aware row abstraction
  - `get<T>(index)` / `get<Index, T>()` (compile-time index)
  - `get_by_name<T>(name)` / `get_by_name_ct<T, Name>()` (compile-time name)
  - `try_get<T>(index)` — noexcept
  - `index_of_name(name)`
- [x] `ColumnSelector` + `RowPredicate` — predicate system for filtering
  - `col("name")`, `col_idx(i)`, `col_ct<Name>()` factories
  - `.cmp_eq / ne / lt / le / gt / ge(value)`
  - Logical combinators: `&&`, `||`, `!`
- [x] CI pipeline (GitHub Actions)
- [x] Tests for parser and row

---

## To Do

### Core — required for v1

- [ ] **`Column` / `Series`** (`include/csvreader/column.hpp`)
  - Typed or string-backed storage for a single column
  - `operator[]` by index
  - `size()`, `name()`
  - Basic stats: `mean()`, `min()`, `max()`, `sum()`, `count()`, `std()`
  - `unique()` — distinct values
  - `value_counts()` — frequency map

- [ ] **`DataFrame`** (`include/csvreader/dataframe.hpp`)
  - Constructed from `CSVParser` (already wired in `csvreader.hpp`)
  - `shape()` → `{rows, cols}`
  - `columns()` → list of column names
  - `operator[]("col")` → `Column`
  - `iloc(row_idx)` → `RowView`
  - `head(n)` / `tail(n)` → sub-DataFrame
  - `filter(RowPredicate)` → filtered DataFrame (predicates already built)
  - `select({"col1", "col2"})` → column projection
  - `describe()` → per-column stats summary

- [ ] **`stats.hpp`** (`include/csvreader/stats.hpp`)
  - Free functions operating on `Column` or raw ranges
  - `mean`, `median`, `variance`, `std_dev`, `min`, `max`, `sum`, `count`

- [ ] **`utils.hpp`** (`include/csvreader/utils.hpp`)
  - String trimming, type detection helpers, anything shared internally

### Display — required for v1

- [ ] `DataFrame::to_string()` / `operator<<` — tabular console output
- [ ] `DataFrame::head(n)` printable output (like `df.head()` in pandas)
- [ ] `DataFrame::info()` — column names, types, non-null counts

### Write support — required for v1

- [ ] `DataFrame::to_csv(filename)` — write DataFrame back to a CSV file

### Nice to have — post v1

- [ ] `DataFrame::sort_by("col", ascending)` — row sorting
- [ ] `DataFrame::drop("col")` — remove a column
- [ ] `DataFrame::rename({{"old", "new"}})` — rename columns
- [ ] `DataFrame::apply(col, fn)` — apply a transform to a column
- [ ] `DataFrame::groupby("col")` — grouped aggregation
- [ ] `DataFrame::merge(other, on)` — join two DataFrames
- [ ] Multi-delimiter support at runtime (currently compile-time only)
- [ ] Streaming / large-file support (lazy row iteration without loading all into memory)
- [ ] NaN / null value handling

---

## v1 Release Checklist

- [ ] `DataFrame`, `Column`, `stats.hpp`, `utils.hpp` implemented
- [ ] `CSVReader::read(file)` returns a usable `DataFrame`
- [ ] `head()`, `shape()`, `describe()`, `filter()`, `select()` working
- [ ] `to_csv()` working
- [ ] Tests for `DataFrame` and `Column`
- [ ] README with usage examples
- [ ] Version tag `v1.0.0`
