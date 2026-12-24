#pragma once

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <map>
#include <optional>
#include <ostream>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

#include "column.hpp"
#include "parser.hpp"
#include "row.hpp"
#include "tokenizer.hpp"
#include "utils.hpp"

namespace CSVReader {

    /// @brief What read() does with rows that have the wrong number of fields.
    enum class RaggedRows : std::uint8_t {
        Error,        ///< Any row with a different field count is an error.
        PadWithNull,  ///< Short rows are padded with nulls; long rows are
                      ///< still an error.
    };

    /// @brief Options for read().
    struct ReadOptions {
        char delimiter = ',';  ///< One of , ; \t |
        bool has_header = true;
        std::vector<std::string> null_tokens{default_null_tokens.begin(),
                                             default_null_tokens.end()};
        std::size_t infer_rows =
            0;  ///< Ignored: inference always uses every row.
        std::unordered_map<std::string, DType> dtypes{};  ///< Type overrides.
        RaggedRows ragged = RaggedRows::Error;
    };

    /// @brief Why read() or a DataFrame operation failed.
    struct Error {
        enum class Kind : std::uint8_t {
            FileNotFound,
            EmptyFile,
            UnsupportedDelimiter,
            RaggedRow,
            UnknownColumn,
            TypeMismatch,
            InvalidArgument,
            WriteFailed,
        };

        Kind kind;
        std::string message;
        std::optional<std::size_t> row{};  ///< 0-based data row, if relevant.
    };

    /// @brief DType of the values a column holds.
    [[nodiscard]] inline DType dtype_of(const AnyColumn& column) noexcept {
        return std::visit(
            []<typename T>(const Column<T>&) {
                if constexpr (std::same_as<T, std::int64_t>)
                    return DType::Int64;
                else if constexpr (std::same_as<T, double>)
                    return DType::Double;
                else if constexpr (std::same_as<T, bool>)
                    return DType::Bool;
                else
                    return DType::String;
            },
            column);
    }

    [[nodiscard]] inline const std::string& name_of(
        const AnyColumn& column) noexcept {
        return std::visit(
            [](const auto& c) -> const std::string& { return c.name(); },
            column);
    }

    [[nodiscard]] inline std::size_t size_of(const AnyColumn& column) noexcept {
        return std::visit([](const auto& c) { return c.size(); }, column);
    }

    /// @brief Lower-case name of a DType: bool, int64, double, string, null.
    [[nodiscard]] constexpr std::string_view dtype_name(
        const DType type) noexcept {
        switch (type) {
            case DType::Bool:
                return "bool";
            case DType::Int64:
                return "int64";
            case DType::Double:
                return "double";
            case DType::String:
                return "string";
            case DType::Null:
                break;
        }
        return "null";
    }

    /// @brief Options for DataFrame::to_string() and operator<<.
    struct DisplayOptions {
        std::size_t max_rows =
            60;  ///< More rows than this are cut; 0 = no limit.
        std::size_t truncated_rows =
            10;  ///< Rows shown when cut (half at each end).
        std::size_t max_columns =
            20;  ///< More columns than this are cut; 0 = no limit.
        std::size_t max_colwidth =
            50;  ///< Longer cells end in "..."; 0 = no limit.
        std::string null_text = "NA";
    };

    /// @brief Options for DataFrame::to_csv().
    struct WriteOptions {
        char delimiter = ',';  ///< Any character but '"', '\r', '\n'.
        bool header = true;
        std::string null_text{};             ///< Written for nulls.
        std::string line_terminator = "\n";  ///< "\n", "\r\n" or "\r".
    };

    namespace detail {
        /// @brief Number of UTF-8 code points (bytes that are not 10xxxxxx).
        [[nodiscard]] inline std::size_t utf8_width(const std::string_view s) {
            return static_cast<std::size_t>(
                std::ranges::count_if(s, [](const char c) {
                    return (static_cast<unsigned char>(c) & 0xC0) != 0x80;
                }));
        }

        /// @brief Escape \n \r \t and cut to max_width code points ("..." at
        /// the end); 0 = no limit. Never splits a code point.
        [[nodiscard]] inline std::string display_text(
            const std::string_view s, const std::size_t max_width) {
            std::string text;
            text.reserve(s.size());
            for (const char c : s) {
                if (c == '\n')
                    text += "\\n";
                else if (c == '\r')
                    text += "\\r";
                else if (c == '\t')
                    text += "\\t";
                else
                    text += c;
            }
            if (max_width == 0 || utf8_width(text) <= max_width) return text;
            if (max_width <= 3) return std::string(max_width, '.');
            const auto keep = max_width - 3;
            std::size_t points = 0;
            std::size_t cut = 0;
            for (; cut < text.size(); ++cut) {
                const bool starts =
                    (static_cast<unsigned char>(text[cut]) & 0xC0) != 0x80;
                if (starts && points++ == keep) break;
            }
            return text.substr(0, cut) + "...";
        }

        /**
         * @brief Which of n items to show: all if n <= limit, limit is 0 or
         * keep >= n; else the first ceil(keep / 2) and last floor(keep / 2)
         * around a nullopt marker.
         */
        [[nodiscard]] inline std::vector<std::optional<std::size_t>>
        shown_indices(const std::size_t n, const std::size_t limit,
                      const std::size_t keep) {
            std::vector<std::optional<std::size_t>> out;
            if (limit == 0 || n <= limit || keep >= n) {
                for (std::size_t i = 0; i < n; ++i) out.emplace_back(i);
                return out;
            }
            const auto head = (keep + 1) / 2;
            const auto tail = keep / 2;
            for (std::size_t i = 0; i < head; ++i) out.emplace_back(i);
            out.emplace_back(std::nullopt);
            for (std::size_t i = n - tail; i < n; ++i) out.emplace_back(i);
            return out;
        }

        /// @brief 512 -> "512 bytes", 2048 -> "2.0 KB" (powers of 1024).
        [[nodiscard]] inline std::string human_bytes(const std::size_t bytes) {
            if (bytes < 1024) return std::format("{} bytes", bytes);
            constexpr std::array units{"KB", "MB", "GB", "TB"};
            double value = static_cast<double>(bytes) / 1024.0;
            std::size_t unit = 0;
            while (value >= 1024.0 && unit + 1 < units.size()) {
                value /= 1024.0;
                ++unit;
            }
            return std::format("{:.1f} {}", value, units[unit]);
        }
    }  // namespace detail

    /**
     * @brief A table of named, typed, nullable columns of equal length.
     */
    class DataFrame {
    public:
        DataFrame() = default;

        /**
         * @brief Build a DataFrame from columns.
         * @throws std::invalid_argument if the columns differ in length or
         * two share a name.
         */
        explicit DataFrame(std::vector<AnyColumn> columns)
            : columns_(std::move(columns)) {
            rows_ = columns_.empty() ? 0 : size_of(columns_.front());
            names_.reserve(columns_.size());
            for (std::size_t i = 0; i < columns_.size(); ++i) {
                const auto& name = name_of(columns_[i]);
                if (size_of(columns_[i]) != rows_)
                    throw std::invalid_argument(std::format(
                        "DataFrame: column '{}' has {} rows, expected {}", name,
                        size_of(columns_[i]), rows_));
                if (!index_.emplace(name, i).second)
                    throw std::invalid_argument(
                        std::format("DataFrame: duplicate column '{}'", name));
                names_.push_back(name);
            }
        }

        /// @brief {rows, columns}
        [[nodiscard]] std::pair<std::size_t, std::size_t> shape()
            const noexcept {
            return {rows_, columns_.size()};
        }

        [[nodiscard]] std::size_t num_rows() const noexcept { return rows_; }

        [[nodiscard]] std::size_t num_columns() const noexcept {
            return columns_.size();
        }

        /// @brief True if there are no rows or no columns.
        [[nodiscard]] bool empty() const noexcept {
            return rows_ == 0 || columns_.empty();
        }

        /// @brief Column names, in order (moved out of a temporary frame).
        [[nodiscard]] const std::vector<std::string>& columns()
            const& noexcept {
            return names_;
        }
        [[nodiscard]] std::vector<std::string> columns() && noexcept {
            return std::move(names_);
        }
        const std::vector<std::string>& columns() const&& = delete;

        /// @brief Column types, in order.
        [[nodiscard]] std::vector<DType> dtypes() const {
            std::vector<DType> out;
            out.reserve(columns_.size());
            for (const auto& c : columns_) out.push_back(dtype_of(c));
            return out;
        }

        [[nodiscard]] bool contains(const std::string_view name) const {
            return index_.contains(name);
        }

        /**
         * @brief Column by name, or nullptr.
         * On a temporary DataFrame (e.g. df.describe().column("x")) the column
         * is moved out and returned as an optional instead, so no pointer into
         * the destroyed frame can be kept.
         */
        [[nodiscard]] const AnyColumn* column(
            const std::string_view name) const& {
            const auto it = index_.find(name);
            return it == index_.end() ? nullptr : &columns_[it->second];
        }
        [[nodiscard]] std::optional<AnyColumn> column(
            const std::string_view name) && {
            const auto it = index_.find(name);
            if (it == index_.end()) return std::nullopt;
            return std::move(columns_[it->second]);
        }
        const AnyColumn* column(std::string_view name) const&& = delete;

        /// @brief Typed column by name; nullptr if missing or of another type.
        template <ColumnType T>
        [[nodiscard]] const Column<T>* get(const std::string_view name) const& {
            const auto* c = column(name);
            return c ? std::get_if<Column<T>>(c) : nullptr;
        }

        /// @brief On a temporary DataFrame: the column moved out, or nullopt.
        template <ColumnType T>
        [[nodiscard]] std::optional<Column<T>> get(
            const std::string_view name) && {
            const auto it = index_.find(name);
            if (it == index_.end()) return std::nullopt;
            auto* c = std::get_if<Column<T>>(&columns_[it->second]);
            if (c == nullptr) return std::nullopt;
            return std::move(*c);
        }

        template <ColumnType T>
        const Column<T>* get(std::string_view name) const&& = delete;

        /// @brief First n rows (all rows if n is larger).
        [[nodiscard]] DataFrame head(const std::size_t n = 5) const {
            return slice(0, std::min(n, rows_));
        }

        /// @brief Last n rows (all rows if n is larger).
        [[nodiscard]] DataFrame tail(const std::size_t n = 5) const {
            const auto k = std::min(n, rows_);
            return slice(rows_ - k, k);
        }

        /// @brief The named columns, in the order given.
        [[nodiscard]] std::expected<DataFrame, Error> select(
            const std::initializer_list<std::string_view> names) const {
            return select_impl(names);
        }

        template <std::ranges::input_range R>
            requires std::convertible_to<std::ranges::range_reference_t<R>,
                                         std::string_view>
        [[nodiscard]] std::expected<DataFrame, Error> select(
            const R& names) const {
            return select_impl(names);
        }

        /**
         * @brief Rows for which the predicate is true.
         * Semantics: each row is seen as text (integers and doubles in their
         * shortest exact form, bools as "true" / "false") and each comparison
         * parses its cell as the comparison's value type; a cell that does not
         * parse, and every null, makes the comparison false (and its negation
         * true).
         * Predicates built only from col() / col_idx() / col_ct<>()
         * comparisons and &&, ||, ! are evaluated directly on the typed
         * columns, with the same results; predicates containing a hand-written
         * callable are evaluated row by row.
         */
        [[nodiscard]] DataFrame filter(const RowPredicate& predicate) const {
            if (rows_ == 0) return take({});
            if (predicate.is_structured()) {
                const auto mask = evaluate(predicate.node());
                std::vector<std::size_t> keep;
                for (std::size_t r = 0; r < rows_; ++r)
                    if (mask[r] != 0) keep.push_back(r);
                return take(keep);
            }
            return filter_rows(predicate);
        }

        /**
         * @brief Summary statistics per column, like pandas' describe().
         * If any column is numeric (Int64 or Double): one Double column per
         * numeric column, with rows count, mean, std, min, 25%, 50%, 75%,
         * max. Nulls are skipped; a statistic with no data (e.g. std of one
         * value) is null. Bool and String columns are left out.
         * Otherwise: one String column per column, with rows count, unique,
         * top (most frequent value, first seen wins ties) and freq.
         * The first column, "statistic", names the rows (underscores are
         * prepended if a data column already uses that name).
         */
        [[nodiscard]] DataFrame describe() const {
            if (columns_.empty()) return {};
            const bool numeric =
                std::ranges::any_of(columns_, [](const AnyColumn& c) {
                    const auto t = dtype_of(c);
                    return t == DType::Int64 || t == DType::Double;
                });

            std::string label = "statistic";
            while (contains(label)) label.insert(0, "_");

            std::vector<AnyColumn> out;
            out.emplace_back(Column<std::string>(
                std::move(label),
                numeric
                    ? std::vector<std::string>{"count", "mean", "std", "min",
                                               "25%", "50%", "75%", "max"}
                    : std::vector<std::string>{"count", "unique", "top",
                                               "freq"}));

            for (const auto& c : columns_) {
                std::visit(
                    [&]<typename T>(const Column<T>& col) {
                        if constexpr (NumericColumnType<T>) {
                            const auto as_double = [](const std::optional<T>& v)
                                -> std::optional<double> {
                                if (!v) return std::nullopt;
                                return static_cast<double>(*v);
                            };
                            std::vector<std::optional<double>> values{
                                static_cast<double>(col.count()),
                                stats::mean(col),
                                stats::std_dev(col),
                                as_double(col.min()),
                                stats::quantile(col, 0.25),
                                stats::quantile(col, 0.5),
                                stats::quantile(col, 0.75),
                                as_double(col.max())};
                            out.emplace_back(
                                Column<double>(col.name(), std::move(values)));
                        } else if (!numeric) {
                            const auto counts = col.value_counts();
                            std::vector<std::optional<std::string>> values{
                                std::to_string(col.count()),
                                std::to_string(counts.size()), std::nullopt,
                                std::nullopt};
                            if (!counts.empty()) {
                                if constexpr (std::same_as<T, bool>)
                                    values[2] =
                                        counts.front().first ? "true" : "false";
                                else
                                    values[2] = counts.front().first;
                                values[3] =
                                    std::to_string(counts.front().second);
                            }
                            out.emplace_back(Column<std::string>(
                                col.name(), std::move(values)));
                        }
                    },
                    c);
            }
            return DataFrame(std::move(out));
        }

        /**
         * @brief The frame as an aligned text table, like pandas.
         * A row-number column comes first; values are right-aligned. Long
         * frames show the first and last rows around a "..." row, wide frames
         * the first and last columns around a "..." column, and a
         * "[rows x columns]" footer is added when anything was cut. Newlines,
         * carriage returns and tabs inside cells are shown as \n, \r, \t.
         * Widths count UTF-8 code points (wide CJK characters count as one).
         */
        [[nodiscard]] std::string to_string(
            const DisplayOptions& options = {}) const {
            if (columns_.empty()) return "Empty DataFrame";
            if (rows_ == 0) {
                std::string out = "Empty DataFrame\nColumns: [";
                for (std::size_t c = 0; c < names_.size(); ++c) {
                    if (c) out += ", ";
                    out += detail::display_text(names_[c], 0);
                }
                return out + "]";
            }

            const auto rows = detail::shown_indices(rows_, options.max_rows,
                                                    options.truncated_rows);
            const auto cols = detail::shown_indices(
                columns_.size(), options.max_columns, options.max_columns);

            std::vector<std::vector<std::string>> grid(rows.size() + 1);
            grid[0].emplace_back();
            for (std::size_t i = 0; i < rows.size(); ++i)
                grid[i + 1].push_back(rows[i] ? std::to_string(*rows[i])
                                              : "...");
            for (const auto& c : cols) {
                grid[0].push_back(
                    c ? detail::display_text(names_[*c], options.max_colwidth)
                      : "...");
                for (std::size_t i = 0; i < rows.size(); ++i) {
                    if (!c || !rows[i]) {
                        grid[i + 1].emplace_back("...");
                        continue;
                    }
                    const auto text =
                        CSVReader::cell_text(columns_[*c], *rows[i]);
                    grid[i + 1].push_back(
                        detail::display_text(text ? *text : options.null_text,
                                             options.max_colwidth));
                }
            }

            std::vector<std::size_t> widths(grid[0].size(), 0);
            for (const auto& line : grid)
                for (std::size_t c = 0; c < line.size(); ++c)
                    widths[c] =
                        std::max(widths[c], detail::utf8_width(line[c]));

            std::string out;
            for (std::size_t r = 0; r < grid.size(); ++r) {
                if (r) out += '\n';
                std::string line;
                for (std::size_t c = 0; c < grid[r].size(); ++c) {
                    const auto pad = std::string(
                        widths[c] - detail::utf8_width(grid[r][c]), ' ');
                    if (c) line += "  ";
                    line += c == 0 ? grid[r][c] + pad : pad + grid[r][c];
                }
                out += line;
            }
            const auto cut = [](const auto& shown) {
                return std::ranges::any_of(shown,
                                           [](const auto& i) { return !i; });
            };
            if (cut(rows) || cut(cols))
                out += std::format("\n\n[{} rows x {} columns]", rows_,
                                   columns_.size());
            return out;
        }

        /**
         * @brief Approximate memory used by the values, in bytes: each
         * column's buffer, its null mask, and the characters of its strings.
         */
        [[nodiscard]] std::size_t memory_usage() const {
            std::size_t total = 0;
            for (const auto& c : columns_)
                total += std::visit(
                    []<typename T>(const Column<T>& col) {
                        std::size_t bytes =
                            col.size() *
                            (sizeof(typename Column<T>::storage_type) + 1);
                        if constexpr (std::same_as<T, std::string>)
                            for (const auto& s : col.data()) bytes += s.size();
                        return bytes;
                    },
                    c);
            return total;
        }

        /**
         * @brief A summary like pandas' info(): size, one line per column
         * with its non-null count and type, type counts and memory use.
         */
        [[nodiscard]] std::string info() const {
            std::vector<std::array<std::string, 4>> table{
                {"#", "Column", "Non-Null Count", "Dtype"}};
            std::map<std::string_view, std::size_t> type_counts;
            for (std::size_t i = 0; i < columns_.size(); ++i) {
                const auto type = dtype_name(dtype_of(columns_[i]));
                ++type_counts[type];
                const auto non_null = std::visit(
                    [](const auto& col) { return col.count(); }, columns_[i]);
                table.push_back(
                    {std::to_string(i), detail::display_text(names_[i], 50),
                     std::format("{} non-null", non_null), std::string(type)});
            }

            std::array<std::size_t, 4> widths{};
            for (const auto& row : table)
                for (std::size_t c = 0; c < 4; ++c)
                    widths[c] = std::max(widths[c], detail::utf8_width(row[c]));

            std::string out =
                std::format("CSVReader::DataFrame\nRows: {}, Columns: {}\n",
                            rows_, columns_.size());
            const auto emit = [&](const std::array<std::string, 4>& row) {
                std::string line;
                for (std::size_t c = 0; c < 4; ++c) {
                    const auto pad = std::string(
                        widths[c] - detail::utf8_width(row[c]), ' ');
                    if (c) line += "  ";
                    line += c == 0 ? pad + row[c] : row[c] + pad;
                }
                while (!line.empty() && line.back() == ' ') line.pop_back();
                out += line + '\n';
            };
            emit(table[0]);
            emit({std::string(widths[0], '-'), std::string(widths[1], '-'),
                  std::string(widths[2], '-'), std::string(widths[3], '-')});
            for (std::size_t r = 1; r < table.size(); ++r) emit(table[r]);

            out += "dtypes: ";
            if (type_counts.empty()) out += "none";
            bool first = true;
            for (const auto& [type, count] : type_counts) {
                if (!first) out += ", ";
                first = false;
                out += std::format("{}({})", type, count);
            }
            out += "\nmemory usage: " + detail::human_bytes(memory_usage());
            return out;
        }

        /**
         * @brief The frame as CSV text.
         * Fields are quoted only when they contain the delimiter, a quote,
         * \r or \n (or would leave a one-column line blank); quotes are
         * doubled. Every record, including the last, ends with the line
         * terminator. Values use the same text as cell_text(); nulls are
         * written as null_text.
         * Reading the result back with the original dtypes as overrides gives
         * the same frame, except that string cells equal to a null token
         * (such as "" or "NA") come back as nulls, and non-finite doubles do
         * not survive.
         */
        [[nodiscard]] std::expected<std::string, Error> to_csv_string(
            const WriteOptions& options = {}) const {
            if (options.delimiter == '"' || options.delimiter == '\n' ||
                options.delimiter == '\r')
                return std::unexpected(Error{
                    Error::Kind::InvalidArgument,
                    "to_csv: the delimiter cannot be a quote or line break"});
            if (options.line_terminator != "\n" &&
                options.line_terminator != "\r\n" &&
                options.line_terminator != "\r")
                return std::unexpected(Error{
                    Error::Kind::InvalidArgument,
                    "to_csv: line_terminator must be \\n, \\r\\n or \\r"});

            const std::string specials{'"', '\r', '\n', options.delimiter};
            const bool single = columns_.size() == 1;
            std::string out;
            const auto field = [&](const std::string_view text) {
                if (text.find_first_of(specials) == std::string_view::npos &&
                    !(single && text.empty())) {
                    out += text;
                    return;
                }
                out += '"';
                for (const char ch : text) {
                    if (ch == '"') out += '"';
                    out += ch;
                }
                out += '"';
            };

            if (columns_.empty()) return out;
            if (options.header) {
                for (std::size_t c = 0; c < names_.size(); ++c) {
                    if (c) out += options.delimiter;
                    field(names_[c]);
                }
                out += options.line_terminator;
            }
            for (std::size_t r = 0; r < rows_; ++r) {
                for (std::size_t c = 0; c < columns_.size(); ++c) {
                    if (c) out += options.delimiter;
                    const auto text = CSVReader::cell_text(columns_[c], r);
                    field(text ? *text : options.null_text);
                }
                out += options.line_terminator;
            }
            return out;
        }

        /// @brief Write the frame to a CSV file (see to_csv_string()).
        [[nodiscard]] std::expected<void, Error> to_csv(
            const std::string_view path,
            const WriteOptions& options = {}) const {
            auto text = to_csv_string(options);
            if (!text) return std::unexpected(std::move(text.error()));
            std::ofstream out(std::string(path), std::ios::binary);
            if (!out.is_open())
                return std::unexpected(
                    Error{Error::Kind::WriteFailed,
                          std::format("cannot open '{}' for writing", path)});
            out.write(text->data(), static_cast<std::streamsize>(text->size()));
            out.flush();
            if (!out)
                return std::unexpected(
                    Error{Error::Kind::WriteFailed,
                          std::format("failed while writing '{}'", path)});
            return {};
        }

    private:
        /// @brief Row-by-row filter: renders each row as text for the
        /// predicate.
        [[nodiscard]] DataFrame filter_rows(
            const RowPredicate& predicate) const {
            std::vector<std::size_t> keep;
            std::vector<std::optional<std::string>> cells(columns_.size());
            std::vector<std::string_view> views(columns_.size());
            for (std::size_t r = 0; r < rows_; ++r) {
                for (std::size_t c = 0; c < columns_.size(); ++c)
                    cells[c] = CSVReader::cell_text(columns_[c], r);
                for (std::size_t c = 0; c < columns_.size(); ++c)
                    views[c] = cells[c] ? std::string_view(*cells[c])
                                        : std::string_view{};
                if (predicate(RowView(views, &names_))) keep.push_back(r);
            }
            return take(keep);
        }

        /// @brief Match mask (one byte per row) for a structured predicate.
        [[nodiscard]] std::vector<std::uint8_t> evaluate(
            const detail::PredicatePtr& p) const {
            return std::visit(
                [this](const auto& n) -> std::vector<std::uint8_t> {
                    using N = std::decay_t<decltype(n)>;
                    if constexpr (std::same_as<N, detail::CompareNode>) {
                        std::vector<std::uint8_t> out(rows_, 0);
                        const auto idx = n.comparison->selector().resolve_index(
                            std::span<const std::string>(names_));
                        if (idx) n.comparison->on_column(columns_[*idx], out);
                        return out;
                    } else if constexpr (std::same_as<N, detail::NotNode>) {
                        auto out = evaluate(n.operand);
                        for (auto& m : out) m = m != 0 ? 0 : 1;
                        return out;
                    } else if constexpr (std::same_as<N, detail::AndNode>) {
                        auto out = evaluate(n.lhs);
                        const auto rhs = evaluate(n.rhs);
                        for (std::size_t r = 0; r < rows_; ++r)
                            out[r] &= rhs[r];
                        return out;
                    } else if constexpr (std::same_as<N, detail::OrNode>) {
                        auto out = evaluate(n.lhs);
                        const auto rhs = evaluate(n.rhs);
                        for (std::size_t r = 0; r < rows_; ++r)
                            out[r] |= rhs[r];
                        return out;
                    } else {
                        throw std::logic_error("evaluate: opaque predicate");
                    }
                },
                p->node);
        }

        std::vector<AnyColumn> columns_;
        std::vector<std::string> names_;
        std::size_t rows_ = 0;

        struct NameHash {
            using is_transparent = void;
            std::size_t operator()(const std::string_view s) const noexcept {
                return std::hash<std::string_view>{}(s);
            }
        };
        std::unordered_map<std::string, std::size_t, NameHash, std::equal_to<>>
            index_;

        [[nodiscard]] DataFrame slice(const std::size_t start,
                                      const std::size_t count) const {
            std::vector<AnyColumn> out;
            out.reserve(columns_.size());
            for (const auto& c : columns_)
                out.push_back(std::visit(
                    [&](const auto& col) -> AnyColumn {
                        return col.slice(start, count);
                    },
                    c));
            return DataFrame(std::move(out));
        }

        [[nodiscard]] DataFrame take(
            const std::span<const std::size_t> rows) const {
            std::vector<AnyColumn> out;
            out.reserve(columns_.size());
            for (const auto& c : columns_)
                out.push_back(std::visit(
                    [&](const auto& col) -> AnyColumn {
                        return col.take(rows);
                    },
                    c));
            return DataFrame(std::move(out));
        }

        template <typename R>
        [[nodiscard]] std::expected<DataFrame, Error> select_impl(
            const R& names) const {
            std::vector<AnyColumn> out;
            std::unordered_set<std::string_view> seen;
            for (const auto& n : names) {
                const std::string_view name = n;
                const auto* c = column(name);
                if (!c)
                    return std::unexpected(
                        Error{Error::Kind::UnknownColumn,
                              std::format("select: no column '{}'", name)});
                if (!seen.insert(name).second)
                    return std::unexpected(Error{
                        Error::Kind::InvalidArgument,
                        std::format("select: column '{}' listed twice", name)});
                out.push_back(*c);
            }
            return DataFrame(std::move(out));
        }
    };

    inline std::ostream& operator<<(std::ostream& os, const DataFrame& df) {
        return os << df.to_string();
    }

    namespace detail {

        /**
         * @brief Make column names unique and non-empty, like pandas:
         * "" -> "Unnamed: i", a repeated "x" -> "x.1", "x.2", ...
         */
        [[nodiscard]] inline std::vector<std::string> unique_names(
            std::vector<std::string> names) {
            std::unordered_set<std::string> used;
            for (std::size_t i = 0; i < names.size(); ++i) {
                if (names[i].empty()) names[i] = std::format("Unnamed: {}", i);
                if (used.contains(names[i])) {
                    const auto base = names[i];
                    for (std::size_t k = 1;; ++k) {
                        auto candidate = std::format("{}.{}", base, k);
                        if (!used.contains(candidate)) {
                            names[i] = std::move(candidate);
                            break;
                        }
                    }
                }
                used.insert(names[i]);
            }
            return names;
        }

        /// @brief The whole file in memory, without a UTF-8 byte order mark.
        [[nodiscard]] inline std::expected<std::string, Error> load_file(
            const std::string_view path) {
            std::ifstream in(std::string(path), std::ios::binary);
            if (!in.is_open())
                return std::unexpected(
                    Error{Error::Kind::FileNotFound,
                          std::format("cannot open '{}'", path)});
            std::string text;
            in.seekg(0, std::ios::end);
            const auto size = in.tellg();
            if (size > 0) {
                text.resize(static_cast<std::size_t>(size));
                in.seekg(0, std::ios::beg);
                in.read(text.data(), static_cast<std::streamsize>(size));
                text.resize(static_cast<std::size_t>(in.gcount()));
            }
            if (text.starts_with("\xEF\xBB\xBF")) text.erase(0, 3);
            return text;
        }

        /**
         * @brief Builds one column while the file is read, parsing each cell
         * straight into the column's current type and widening the type when
         * a cell does not fit (Int64 -> Double, anything -> String). The end
         * result is the same type that inferring from every cell would give.
         * A column that turns into String after holding other values is
         * marked for a second pass, which re-reads its original text.
         */
        class ColumnBuilder {
        public:
            ColumnBuilder(std::string name, const std::optional<DType> forced,
                          const std::size_t expected_rows)
                : name_(std::move(name)),
                  forced_(forced),
                  expected_rows_(expected_rows) {
                if (forced_) start(*forced_);
            }

            /// @brief Add a null (a null token, or padding for a short row).
            void add_null() {
                if (rebuild_) return;
                if (type_ == DType::Null) {
                    ++leading_nulls_;
                    return;
                }
                std::visit([](auto& c) { c.push_null(); }, column_);
            }

            /**
             * @brief Add a non-null cell.
             * @return false if the column has a forced type the cell does not
             * fit (the caller reports a TypeMismatch).
             */
            [[nodiscard]] bool add(const std::string_view cell,
                                   const std::size_t row) {
                if (rebuild_) return true;
                switch (type_) {
                    case DType::Null:
                        start(detect_type(cell));
                        return add(cell, row);
                    case DType::Bool:
                        if (const auto v = parse_bool(cell)) {
                            std::get<Column<bool>>(column_).push_back(*v);
                            return true;
                        }
                        return widen(cell, row);
                    case DType::Int64:
                        if (const auto v = parse_int64(cell)) {
                            if (*v == 0 &&
                                cell.find('-') != std::string_view::npos)
                                negative_zero_rows_.push_back(row);
                            std::get<Column<std::int64_t>>(column_).push_back(
                                *v);
                            return true;
                        }
                        return widen(cell, row);
                    case DType::Double:
                        if (const auto v = parse_double(cell)) {
                            std::get<Column<double>>(column_).push_back(*v);
                            return true;
                        }
                        return widen(cell, row);
                    case DType::String:
                        std::get<Column<std::string>>(column_).push_back(
                            std::string(cell));
                        return true;
                }
                return true;
            }

            /// @brief True if the column needs its text re-read (pass 2).
            [[nodiscard]] bool needs_rebuild() const noexcept {
                return rebuild_;
            }

            /// @brief Start the second pass: the column becomes String.
            void begin_rebuild() {
                Column<std::string> strings(name_);
                strings.reserve(expected_rows_);
                column_ = std::move(strings);
                type_ = DType::String;
                rebuild_ = false;
                leading_nulls_ = 0;
            }

            /// @brief The finished column; an all-null column becomes String.
            [[nodiscard]] AnyColumn finish() && {
                if (type_ == DType::Null) {
                    Column<std::string> nulls(name_);
                    for (std::size_t i = 0; i < leading_nulls_; ++i)
                        nulls.push_null();
                    return nulls;
                }
                return std::move(column_);
            }

        private:
            std::string name_;
            std::optional<DType> forced_;
            std::size_t expected_rows_ = 0;
            DType type_ = DType::Null;
            AnyColumn column_{Column<std::string>()};
            std::size_t leading_nulls_ = 0;
            std::vector<std::size_t> negative_zero_rows_;
            bool rebuild_ = false;

            template <ColumnType T>
            void start_as() {
                Column<T> c(name_);
                c.reserve(expected_rows_);
                for (std::size_t i = 0; i < leading_nulls_; ++i) c.push_null();
                column_ = std::move(c);
            }

            void start(const DType type) {
                switch (type) {
                    case DType::Bool:
                        start_as<bool>();
                        break;
                    case DType::Int64:
                        start_as<std::int64_t>();
                        break;
                    case DType::Double:
                        start_as<double>();
                        break;
                    case DType::Null:
                    case DType::String:
                        start_as<std::string>();
                        break;
                }
                type_ = type == DType::Null ? DType::String : type;
            }

            bool widen(const std::string_view cell, const std::size_t row) {
                if (forced_) return false;
                const auto wider = promote(type_, detect_type(cell));
                if (wider == DType::Double) {
                    const auto& ints = std::get<Column<std::int64_t>>(column_);
                    Column<double> doubles(name_);
                    doubles.reserve(expected_rows_);
                    std::size_t next_negative_zero = 0;
                    for (std::size_t i = 0; i < ints.size(); ++i) {
                        const auto v = ints[i];
                        if (!v) {
                            doubles.push_null();
                            continue;
                        }
                        auto d = static_cast<double>(*v);
                        if (next_negative_zero < negative_zero_rows_.size() &&
                            negative_zero_rows_[next_negative_zero] == i) {
                            d = -0.0;
                            ++next_negative_zero;
                        }
                        doubles.push_back(d);
                    }
                    negative_zero_rows_.clear();
                    column_ = std::move(doubles);
                    type_ = DType::Double;
                    return add(cell, row);
                }
                rebuild_ = true;
                column_ = Column<std::string>(name_);
                return true;
            }
        };

        template <char Delim>
        [[nodiscard]] std::expected<DataFrame, Error> read_text(
            const std::string_view text, const std::string_view path,
            const ReadOptions& options) {
            Tokenizer<Delim> tokens(text);
            const auto expected_rows =
                static_cast<std::size_t>(std::ranges::count(text, '\n') +
                                         std::ranges::count(text, '\r'));
            const std::vector<std::string_view> null_tokens(
                options.null_tokens.begin(), options.null_tokens.end());

            std::vector<std::string> first;
            const auto first_count = tokens.next_record(
                [&first](std::size_t, const std::string_view f) {
                    first.emplace_back(f);
                });
            if (first_count == 0)
                return std::unexpected(
                    Error{Error::Kind::EmptyFile,
                          std::format("'{}' is empty", path)});

            std::vector<std::string> names;
            if (options.has_header) {
                names = std::move(first);
            } else {
                for (std::size_t i = 0; i < first_count; ++i)
                    names.push_back(std::to_string(i));
            }
            names = unique_names(std::move(names));
            const auto ncols = names.size();

            std::vector<ColumnBuilder> builders;
            builders.reserve(ncols);
            for (const auto& name : names) {
                const auto it = options.dtypes.find(name);
                std::optional<DType> forced;
                if (it != options.dtypes.end() && it->second != DType::Null)
                    forced = it->second;
                builders.emplace_back(name, forced, expected_rows);
            }

            struct Mismatch {
                std::size_t row;
                std::string text;
            };
            std::vector<std::optional<Mismatch>> mismatches(ncols);
            const auto add_cell = [&](const std::size_t c,
                                      const std::string_view cell,
                                      const std::size_t row) {
                if (is_null_token(cell, null_tokens)) {
                    builders[c].add_null();
                } else if (!builders[c].add(cell, row) && !mismatches[c]) {
                    mismatches[c] = Mismatch{row, std::string(cell)};
                }
            };

            std::size_t row = 0;
            const auto finish_row =
                [&](const std::size_t count) -> std::optional<Error> {
                if (count > ncols ||
                    (count < ncols && options.ragged == RaggedRows::Error))
                    return Error{
                        Error::Kind::RaggedRow,
                        std::format("row {} has {} fields, expected {}", row,
                                    count, ncols),
                        row};
                for (std::size_t c = count; c < ncols; ++c)
                    builders[c].add_null();
                ++row;
                return std::nullopt;
            };

            if (!options.has_header) {
                for (std::size_t c = 0; c < first.size(); ++c)
                    add_cell(c, first[c], row);
                if (auto e = finish_row(first.size()))
                    return std::unexpected(*e);
            }
            for (;;) {
                const auto count = tokens.next_record(
                    [&](const std::size_t c, const std::string_view f) {
                        if (c < ncols) add_cell(c, f, row);
                    });
                if (count == 0) break;
                if (auto e = finish_row(count)) return std::unexpected(*e);
            }

            for (const auto& [name, type] : options.dtypes) {
                if (std::ranges::find(names, name) == names.end())
                    return std::unexpected(Error{
                        Error::Kind::UnknownColumn,
                        std::format("dtype override for unknown column '{}'",
                                    name)});
                if (type == DType::Null)
                    return std::unexpected(Error{
                        Error::Kind::InvalidArgument,
                        std::format("column '{}' cannot be forced to Null",
                                    name)});
            }
            for (std::size_t c = 0; c < ncols; ++c) {
                if (!mismatches[c]) continue;
                return std::unexpected(Error{
                    Error::Kind::TypeMismatch,
                    std::format("column '{}', row {}: '{}' does not fit the "
                                "requested type",
                                names[c], mismatches[c]->row,
                                mismatches[c]->text),
                    mismatches[c]->row});
            }

            std::vector<std::size_t> rebuild;
            for (std::size_t c = 0; c < ncols; ++c) {
                if (builders[c].needs_rebuild()) {
                    builders[c].begin_rebuild();
                    rebuild.push_back(c);
                }
            }
            if (!rebuild.empty()) {
                tokens.rewind();
                if (options.has_header)
                    (void)tokens.next_record(
                        [](std::size_t, std::string_view) {});
                std::vector<std::uint8_t> wanted(ncols, 0);
                for (const auto c : rebuild) wanted[c] = 1;
                std::size_t r = 0;
                for (;;) {
                    const auto count = tokens.next_record(
                        [&](const std::size_t c, const std::string_view f) {
                            if (c < ncols && wanted[c] != 0) add_cell(c, f, r);
                        });
                    if (count == 0) break;
                    for (const auto c : rebuild)
                        if (c >= count) builders[c].add_null();
                    ++r;
                }
            }

            std::vector<AnyColumn> columns;
            columns.reserve(ncols);
            for (auto& b : builders) columns.push_back(std::move(b).finish());
            return DataFrame(std::move(columns));
        }

        template <char Delim>
        [[nodiscard]] std::expected<DataFrame, Error> read_with(
            const std::string_view path, const ReadOptions& options) {
            auto text = load_file(path);
            if (!text) return std::unexpected(std::move(text.error()));
            return read_text<Delim>(*text, path, options);
        }

    }  // namespace detail

    /**
     * @brief Read a CSV file into a DataFrame.
     * Column types are inferred from every cell (Bool, Int64, Double, else
     * String) unless overridden; cells matching a null token become nulls.
     * The file is read into memory once and parsed in a single pass; only
     * columns that turn out to be text after starting as numbers or bools are
     * read a second time.
     * ReadOptions::infer_rows is accepted for compatibility and no longer
     * changes anything: inference always sees every row.
     */
    [[nodiscard]] inline std::expected<DataFrame, Error> read(
        const std::string_view path, const ReadOptions& options = {}) {
        switch (options.delimiter) {
            case ',':
                return detail::read_with<','>(path, options);
            case ';':
                return detail::read_with<';'>(path, options);
            case '\t':
                return detail::read_with<'\t'>(path, options);
            case '|':
                return detail::read_with<'|'>(path, options);
            default:
                return std::unexpected(
                    Error{Error::Kind::UnsupportedDelimiter,
                          std::format("unsupported delimiter '{}'",
                                      options.delimiter)});
        }
    }

}  // namespace CSVReader
