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
#include "utils.hpp"

namespace CSVReader {

    /// @brief A column of any supported type.
    using AnyColumn = std::variant<Column<std::int64_t>, Column<double>,
                                   Column<bool>, Column<std::string>>;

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
        std::size_t infer_rows = 0;  ///< Rows used for type inference; 0 = all.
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

    namespace detail {
        /**
         * @brief Shortest text that reads back as exactly the same double.
         * Finite whole numbers get ".0" ("3.0", not "3") so they still look
         * like doubles; non-finite values are "inf", "-inf" and "nan".
         */
        [[nodiscard]] inline std::string format_double(const double v) {
            std::array<char, 32> buf{};
            const auto res =
                std::to_chars(buf.data(), buf.data() + buf.size(), v);
            std::string text(buf.data(), res.ptr);
            if (std::isfinite(v) &&
                text.find_first_of(".e") == std::string::npos)
                text += ".0";
            return text;
        }
    }  // namespace detail

    /**
     * @brief A cell as text, or nullopt for a null: integers in decimal,
     * doubles in their shortest exact form (always with "." or "e"), bools as
     * "true" / "false", strings unchanged.
     */
    [[nodiscard]] inline std::optional<std::string> cell_text(
        const AnyColumn& column, const std::size_t row) {
        return std::visit(
            [row]<typename T>(
                const Column<T>& c) -> std::optional<std::string> {
                const auto v = c[row];
                if (!v) return std::nullopt;
                if constexpr (std::same_as<T, std::string>)
                    return *v;
                else if constexpr (std::same_as<T, bool>)
                    return *v ? "true" : "false";
                else if constexpr (std::same_as<T, double>)
                    return detail::format_double(*v);
                else
                    return std::to_string(*v);
            },
            column);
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
         * Each row is shown to the predicate as text: integers and doubles in
         * their shortest exact form, bools as "true" / "false". A null is a
         * default string_view, which never parses, so every comparison with
         * a null is false (and its negation is true).
         */
        [[nodiscard]] DataFrame filter(const RowPredicate& predicate) const {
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

        using RawCell = std::optional<std::string>;  ///< nullopt = padded

        [[nodiscard]] inline bool cell_is_null(
            const RawCell& cell,
            const std::span<const std::string_view> null_tokens) {
            return !cell || is_null_token(*cell, null_tokens);
        }

        /**
         * @brief Infer a column type from its first `limit` cells (0 = all).
         * If the sampled cells are all null, the whole column is used, so a
         * sample of nulls never locks the column to String.
         */
        [[nodiscard]] inline DType infer_cells(
            const std::vector<RawCell>& cells,
            const std::span<const std::string_view> null_tokens,
            const std::size_t limit) {
            const auto scan = [&](const std::size_t n) {
                auto result = DType::Null;
                for (std::size_t i = 0; i < n && result != DType::String; ++i) {
                    if (cell_is_null(cells[i], null_tokens)) continue;
                    result = promote(result, detect_type(*cells[i]));
                }
                return result;
            };
            auto result =
                scan(limit == 0 ? cells.size() : std::min(limit, cells.size()));
            if (result == DType::Null) result = scan(cells.size());
            return result == DType::Null ? DType::String : result;
        }

        template <ColumnType T>
        [[nodiscard]] std::optional<T> parse_cell(const std::string& text) {
            if constexpr (std::same_as<T, std::string>)
                return text;
            else if constexpr (std::same_as<T, bool>)
                return parse_bool(text);
            else if constexpr (std::same_as<T, std::int64_t>)
                return parse_int64(text);
            else
                return parse_double(text);
        }

        /// @return the column, or the first row that does not parse as T.
        template <ColumnType T>
        [[nodiscard]] std::expected<AnyColumn, std::size_t> build_typed(
            const std::string& name, const std::vector<RawCell>& cells,
            const std::span<const std::string_view> null_tokens) {
            Column<T> col(name);
            for (std::size_t i = 0; i < cells.size(); ++i) {
                if (cell_is_null(cells[i], null_tokens)) {
                    col.push_null();
                    continue;
                }
                auto v = parse_cell<T>(*cells[i]);
                if (!v) return std::unexpected(i);
                col.push_back(std::move(*v));
            }
            return AnyColumn(std::move(col));
        }

        [[nodiscard]] inline std::expected<AnyColumn, std::size_t> build_column(
            const std::string& name, const std::vector<RawCell>& cells,
            const DType type,
            const std::span<const std::string_view> null_tokens) {
            switch (type) {
                case DType::Bool:
                    return build_typed<bool>(name, cells, null_tokens);
                case DType::Int64:
                    return build_typed<std::int64_t>(name, cells, null_tokens);
                case DType::Double:
                    return build_typed<double>(name, cells, null_tokens);
                case DType::Null:
                case DType::String:
                    break;
            }
            return build_typed<std::string>(name, cells, null_tokens);
        }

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

        template <char Delim, bool Header>
        [[nodiscard]] std::expected<DataFrame, Error> read_impl(
            const std::string_view path, const ReadOptions& options) {
            std::optional<CSVParser<Delim, Header>> parser;
            try {
                parser.emplace(path);
            } catch (const std::runtime_error&) {
                return std::unexpected(
                    Error{Error::Kind::FileNotFound,
                          std::format("cannot open '{}'", path)});
            }

            std::vector<std::string> names;
            std::optional<CSVRow> first;
            if constexpr (Header) {
                names = parser->headers();
            } else {
                first = parser->read_row();
                if (first)
                    for (std::size_t i = 0; i < first->size(); ++i)
                        names.push_back(std::to_string(i));
            }
            if (names.empty())
                return std::unexpected(
                    Error{Error::Kind::EmptyFile,
                          std::format("'{}' is empty", path)});
            names = unique_names(std::move(names));

            const auto ncols = names.size();
            std::vector<std::vector<RawCell>> cells(ncols);
            std::size_t row = 0;

            const auto add_row = [&](const CSVRow& r) -> std::optional<Error> {
                const auto& f = r.raw_fields();
                if (f.size() > ncols ||
                    (f.size() < ncols && options.ragged == RaggedRows::Error))
                    return Error{
                        Error::Kind::RaggedRow,
                        std::format("row {} has {} fields, expected {}", row,
                                    f.size(), ncols),
                        row};
                for (std::size_t c = 0; c < ncols; ++c) {
                    if (c < f.size())
                        cells[c].emplace_back(std::string(f[c]));
                    else
                        cells[c].emplace_back(std::nullopt);
                }
                ++row;
                return std::nullopt;
            };

            if (first)
                if (auto e = add_row(*first)) return std::unexpected(*e);
            while (auto r = parser->read_row())
                if (auto e = add_row(*r)) return std::unexpected(*e);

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

            const std::vector<std::string_view> tokens(
                options.null_tokens.begin(), options.null_tokens.end());

            std::vector<AnyColumn> columns;
            columns.reserve(ncols);
            for (std::size_t c = 0; c < ncols; ++c) {
                const auto forced = options.dtypes.find(names[c]);
                if (forced != options.dtypes.end()) {
                    auto built = build_column(names[c], cells[c],
                                              forced->second, tokens);
                    if (!built)
                        return std::unexpected(
                            Error{Error::Kind::TypeMismatch,
                                  std::format(
                                      "column '{}', row {}: '{}' does not fit "
                                      "the requested type",
                                      names[c], built.error(),
                                      *cells[c][built.error()]),
                                  built.error()});
                    columns.push_back(std::move(*built));
                    continue;
                }

                auto type = infer_cells(cells[c], tokens, options.infer_rows);
                auto built = build_column(names[c], cells[c], type, tokens);
                if (!built) {
                    type = infer_cells(cells[c], tokens, 0);
                    built = build_column(names[c], cells[c], type, tokens);
                }
                columns.push_back(std::move(*built));
            }

            return DataFrame(std::move(columns));
        }

        template <char Delim>
        [[nodiscard]] std::expected<DataFrame, Error> read_with(
            const std::string_view path, const ReadOptions& options) {
            return options.has_header ? read_impl<Delim, true>(path, options)
                                      : read_impl<Delim, false>(path, options);
        }

    }  // namespace detail

    /**
     * @brief Read a CSV file into a DataFrame.
     * Column types are inferred (Bool, Int64, Double, else String) unless
     * overridden; cells matching a null token become nulls.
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
