---
description: >-
  Reference for every public type and function in csvreader: read(),
  DataFrame, Column, the filter predicates, statistics, CSVParser and the
  option and error types.
---

# Reference

Everything is in the `CSVReader` namespace, and the statistics are in
`CSVReader::stats`. `#include <csvreader/csvreader.hpp>` brings in all of it.

## Reading

`std::expected<DataFrame, Error> read(std::string_view path, const ReadOptions& options = {})`
:   Read a CSV file into a frame. Column types are inferred from every cell
    unless `options.dtypes` forces them. See [Reading CSV](reading.md).

`struct ReadOptions`
:   `char delimiter = ','`: one of `,` `;` `\t` `|`.<br>
    `bool has_header = true`: `false` names the columns `0`, `1`, ….<br>
    `std::vector<std::string> null_tokens`: cells that become nulls; by
    default `""`, `NA`, `N/A`, `NaN`, `nan`, `null`, `NULL`.<br>
    `std::unordered_map<std::string, DType> dtypes`: forced column types.<br>
    `RaggedRows ragged = RaggedRows::Error`: what to do with uneven rows.<br>
    `std::size_t infer_rows = 0`: ignored; kept so older code compiles.

`enum class RaggedRows { Error, PadWithNull }`
:   `Error` fails on any row with the wrong number of fields. `PadWithNull`
    pads short rows with nulls; long rows are still an error.

`inline constexpr std::array<std::string_view, 7> default_null_tokens`
:   The default `null_tokens`.

## Errors

`struct Error`
:   `Kind kind`, a readable `std::string message`, and
    `std::optional<std::size_t> row`, the data row counting from 0 when the
    error is about one row.

`enum class Error::Kind`
:   `FileNotFound`, `EmptyFile`, `UnsupportedDelimiter`, `RaggedRow`,
    `UnknownColumn`, `TypeMismatch`, `InvalidArgument`, `WriteFailed`.

## Types

`enum class DType { Null, Bool, Int64, Double, String }`
:   A column's type. `Null` only appears while a type is being inferred; a
    finished column is never `Null`.

`std::string_view dtype_name(DType type)`
:   `"bool"`, `"int64"`, `"double"`, `"string"` or `"null"`.

`template <typename T> concept ColumnType`
:   `std::int64_t`, `double`, `bool` or `std::string`.

`using AnyColumn = std::variant<Column<std::int64_t>, Column<double>, Column<bool>, Column<std::string>>`
:   A column of any type.

`DType dtype_of(const AnyColumn&)`, `const std::string& name_of(const AnyColumn&)`, `std::size_t size_of(const AnyColumn&)`
:   The type, name and length of any column.

`std::optional<std::string> cell_text(const AnyColumn& column, std::size_t row)`
:   A cell as text, or `std::nullopt` for a null. Doubles use their shortest
    exact form with a `.` or `e`; bools are `true` and `false`.

## DataFrame

`explicit DataFrame(std::vector<AnyColumn> columns)`
:   Build a frame from columns. Throws `std::invalid_argument` if they differ
    in length or two share a name. `DataFrame()` is an empty frame.

`std::pair<std::size_t, std::size_t> shape()`, `num_rows()`, `num_columns()`
:   The number of rows and columns.

`bool empty()`
:   True if there are no rows or no columns.

`const std::vector<std::string>& columns()`
:   Column names, in order.

`std::vector<DType> dtypes()`
:   Column types, in order.

`bool contains(std::string_view name)`
:   True if a column has this name.

`const AnyColumn* column(std::string_view name)`
:   The column, or `nullptr`. On a temporary frame it returns
    `std::optional<AnyColumn>`, moving the column out.

`template <ColumnType T> const Column<T>* get(std::string_view name)`
:   The column as `Column<T>`, or `nullptr` if it is missing or holds
    another type. On a temporary frame it returns `std::optional<Column<T>>`.

`DataFrame head(std::size_t n = 5)`, `DataFrame tail(std::size_t n = 5)`
:   The first or last `n` rows, or all of them if there are fewer.

`std::expected<DataFrame, Error> select(names)`
:   The named columns in the given order, from a braced list or any range of
    strings. `UnknownColumn` for a missing name, `InvalidArgument` for a
    repeated one.

`DataFrame filter(const RowPredicate& predicate)`
:   The rows the predicate is true for. See [Filtering](filtering.md).

`DataFrame describe()`
:   Count, mean, standard deviation, minimum, quartiles and maximum for each
    numeric column, as `Double` columns. With no numeric columns: count,
    unique, top and freq for every column, as `String` columns. The first
    column, `statistic`, labels the rows.

`std::string info()`
:   Size, one line per column with its non-null count and type, type counts
    and memory use.

`std::size_t memory_usage()`
:   Approximate bytes used by the values, null masks and string characters.

`std::string to_string(const DisplayOptions& options = {})`, `std::ostream& operator<<(std::ostream&, const DataFrame&)`
:   The frame as an aligned table.

`std::expected<std::string, Error> to_csv_string(const WriteOptions& options = {})`
:   The frame as CSV text. See [Writing CSV](writing.md).

`std::expected<void, Error> to_csv(std::string_view path, const WriteOptions& options = {})`
:   Write the frame to a file. `WriteFailed` if it can't be written.

## Options

`struct DisplayOptions`
:   `std::size_t max_rows = 60`, `truncated_rows = 10`, `max_columns = 20`,
    `max_colwidth = 50`; `0` means no limit. `std::string null_text = "NA"`.

`struct WriteOptions`
:   `char delimiter = ','`, `bool header = true`, `std::string null_text`
    (empty by default), `std::string line_terminator = "\n"`.

## Column

`template <ColumnType T> class Column`
:   A named column of `T` values with a null flag per row. Bool values are
    stored as `std::uint8_t` (`storage_type`).

`Column(std::string name)`, `Column(std::string name, std::vector<T> values)`, `Column(std::string name, std::vector<std::optional<T>> values)`
:   An empty column, a column with no nulls, or one where `std::nullopt`
    marks a null.

`void push_back(T value)`, `void push_null()`, `void reserve(std::size_t n)`, `std::size_t capacity()`
:   Add a value or a null, and manage capacity like `std::vector`.

`const std::string& name()`, `std::size_t size()`, `bool empty()`
:   The name and number of rows, nulls included.

`bool is_null(std::size_t i)`, `std::size_t null_count()`, `std::size_t count()`
:   Whether row `i` is null, how many rows are null, and how many aren't.

`std::optional<T> operator[](std::size_t i)`
:   The value at row `i`, or `std::nullopt` for a null.

`std::span<const storage_type> data()`
:   All slots in one buffer; nulls hold `storage_type{}`.

`values()`
:   A lazy view of the non-null values. Not available on a temporary column.

`T sum()`, `std::optional<double> mean()`, `std::optional<double> std()`
:   Numeric columns only. `sum()` throws `std::overflow_error` if an `int64`
    total overflows. `std()` is the sample standard deviation.

`std::optional<T> min()`, `std::optional<T> max()`
:   The smallest and largest non-null values.

`Column slice(std::size_t start, std::size_t count)`
:   Rows `[start, start + count)`, cut short at the end of the column.

`Column take(std::span<const std::size_t> rows)`
:   The given rows in the given order. Throws `std::out_of_range` for a row
    past the end.

`std::vector<T> unique()`
:   Distinct non-null values, in the order first seen.

`std::vector<std::pair<T, std::size_t>> value_counts()`
:   Each distinct value with how often it occurs, most frequent first.

## Filter predicates

`ColumnSelector col(std::string_view name)`, `ColumnSelector col_idx(std::size_t index)`, `template <fixed_string Name> ColumnSelector col_ct()`
:   Pick a column by name, by position, or by a compile-time name.

`RowPredicate cmp_eq(v)`, `cmp_ne(v)`, `cmp_lt(v)`, `cmp_le(v)`, `cmp_gt(v)`, `cmp_ge(v)`
:   Compare the column with `v`: any integer type, floating-point type or
    `std::string`. Nulls and cells that don't parse as `v`'s type are false.

`RowPredicate operator&&(RowPredicate, RowPredicate)`, `operator||`, `operator!`
:   Combine predicates.

`class RowPredicate`
:   A condition on a row. Built from comparisons, or from any function
    `bool(const RowView&)`. `is_structured()` is true when it runs on the
    typed columns without a function of your own; `operator()` evaluates
    it on one `RowView`. A default-constructed predicate is empty.

`class RowView`
:   One row as text, given to your own predicates. `size()`, `raw(i)`,
    `get<T>(i)`, `get<Index, T>()`, `get_by_name<T>(name)`,
    `get_by_name_ct<T, Name>()`, `try_get<T>(i)`.

## Statistics

These work on a `Column`, or on any range of numbers, including ranges of
`std::optional` where `std::nullopt` is skipped.

`stats::count(r)`
:   The number of non-null values.

`stats::sum(r)`
:   Integers are added exactly in 128 bits and returned as `std::int64_t`;
    throws `std::overflow_error` if the total doesn't fit. Floating point is
    added as `double`.

`stats::mean(r)`, `stats::median(r)`
:   `std::optional<double>`; `std::nullopt` with no values.

`stats::quantile(r, double q)`
:   The `q`-th quantile with linear interpolation. Throws
    `std::invalid_argument` if `q` is outside `[0, 1]`.

`stats::variance(r, std::size_t ddof = 1)`, `stats::std_dev(r, std::size_t ddof = 1)`
:   `ddof = 1` for a sample, `0` for a population. `std::nullopt` when there
    are no more than `ddof` values.

`stats::min(r)`, `stats::max(r)`
:   The smallest and largest values, for any ordered type.

## Streaming parser

`template <char Delim = ',', bool Header = true> class CSVParser`
:   Reads a file one record at a time, for files too big to load. Throws
    `std::runtime_error` if the file can't be opened.

`std::optional<CSVRow> read_row()`
:   The next record, or `std::nullopt` at the end of the file.

`template <typename... Ts> std::expected<std::tuple<Ts...>, std::string> parse_row()`
:   The next record parsed into a tuple. Fails if the field count differs.

`const std::vector<std::string>& headers()`
:   The header names, when `Header` is `true`.

`class CSVRow`
:   `size()`, `operator[](i)` as `std::string_view`, `as<T>(i)` as
    `std::expected<T, std::string>`, and `raw_fields()`.

`template <CSVParsable T> std::expected<T, std::string> parse_field(std::string_view field)`
:   Parse one field as an integer, floating-point value or string.

## Version

`CSVREADER_VERSION`
:   The version as a string, such as `"1.0.0"`, from `<csvreader/version.hpp>`.

`CSVREADER_VERSION_MAJOR`, `CSVREADER_VERSION_MINOR`, `CSVREADER_VERSION_PATCH`
:   Its parts as numbers.
