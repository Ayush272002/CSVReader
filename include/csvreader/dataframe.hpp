#pragma once

#include <algorithm>
#include <array>
#include <charconv>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <functional>
#include <initializer_list>
#include <optional>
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

        /// @brief Column names, in order.
        [[nodiscard]] const std::vector<std::string>& columns() const noexcept {
            return names_;
        }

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

        /// @brief Column by name, or nullptr.
        [[nodiscard]] const AnyColumn* column(
            const std::string_view name) const {
            const auto it = index_.find(name);
            return it == index_.end() ? nullptr : &columns_[it->second];
        }

        /// @brief Typed column by name; nullptr if missing or of another type.
        template <ColumnType T>
        [[nodiscard]] const Column<T>* get(const std::string_view name) const {
            const auto* c = column(name);
            return c ? std::get_if<Column<T>>(c) : nullptr;
        }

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
                    cells[c] = cell_text(columns_[c], r);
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

        [[nodiscard]] static std::optional<std::string> cell_text(
            const AnyColumn& column, const std::size_t row) {
            return std::visit(
                [row]<typename T>(
                    const Column<T>& c) -> std::optional<std::string> {
                    const auto v = c[row];
                    if (!v) return std::nullopt;
                    if constexpr (std::same_as<T, std::string>) {
                        return *v;
                    } else if constexpr (std::same_as<T, bool>) {
                        return *v ? "true" : "false";
                    } else {
                        std::array<char, 32> buf{};
                        const auto res = std::to_chars(
                            buf.data(), buf.data() + buf.size(), *v);
                        return std::string(buf.data(), res.ptr);
                    }
                },
                column);
        }
    };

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
