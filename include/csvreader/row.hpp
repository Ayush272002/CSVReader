#pragma once

#include <algorithm>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <expected>
#include <format>
#include <functional>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "parser.hpp"

namespace CSVReader {

    /**
     * @brief Compile-time fixed string for use in template-based column
     * lookups. Enables compile-time string comparisons for column names.
     * @tparam N Length of the string (excluding null terminator).
     */
    template <std::size_t N>
    struct fixed_string {
        char data[N + 1]{};

        /**
         * @brief Construct a fixed_string from a string literal.
         * Implicit on purpose, so a string literal can be a template
         * argument: col_ct<"price">().
         * @param s Null-terminated string literal of length N+1
         */
        consteval fixed_string(  // NOLINT(google-explicit-constructor)
            const char (&s)[N + 1]) {
            for (std::size_t i = 0; i < N + 1; ++i) data[i] = s[i];
        }

        /**
         * @brief Implicit conversion to std::string_view.
         */
        explicit consteval operator std::string_view() const {
            return {data, N};
        }
    };

    template <std::size_t N>
    fixed_string(const char (&)[N]) -> fixed_string<N - 1>;

    template <fixed_string S>
    inline constexpr auto fixed_name_v = S;

    /**
     * @brief Concept for valid comparator function types for CSV fields.
     * A valid comparator must be callable with two arguments of type T
     * and return a boolean convertible result.
     */
    template <typename T, typename Comp>
    concept Comparator = requires(T a, T b, Comp c) {
        { c(a, b) } -> std::convertible_to<bool>;
    };

    /**
     * @brief Represents a single row of CSV data.
     * Provides access to fields by index or column name, with typed
     * conversion support via `CSVParsable` types.
     */
    class RowView {
    public:
        using field_span_t = std::span<const std::string_view>;

        RowView() = default;

        /**
         * @brief Construct a RowView.
         * @param fields_ Span of fields in the row.
         * @param header_ptr_ Optional pointer to column headers.
         */
        explicit RowView(
            const field_span_t fields_,
            const std::vector<std::string>* header_ptr_ = nullptr) noexcept
            : fields(fields_), headers_ptr(header_ptr_) {}

        /**
         * @brief Number of fields in the row.
         * @return std::size_t Number of fields.
         */
        [[nodiscard]] constexpr std::size_t size() const noexcept {
            return fields.size();
        }

        /**
         * @brief Access a field by index as a string_view, without a bounds
         * check in release builds (like span::operator[]); debug builds
         * assert index < size(). Use get<T>() for a checked access.
         * @param index Field index
         * @return std::string_view Field value
         */
        [[nodiscard]] constexpr std::string_view raw(
            const std::size_t index) const {
            assert(index < fields.size() && "RowView::raw: index out of range");
            return fields[index];
        }

        /**
         * @brief Get a typed field by index at compile-time.
         * @tparam Index Field index
         * @tparam T Type to parse
         * @return std::expected<T, std::string> Parsed value or error
         */
        template <std::size_t Index, CSVParsable T>
        std::expected<T, std::string> get() const {
            if (Index >= fields.size())
                return std::unexpected(
                    std::format("Field index {} out of range (row size={})",
                                Index, fields.size()));

            return parse_field<T>(fields[Index]);
        }

        /**
         * @brief Get a typed field by runtime index.
         * @tparam T Type to parse
         * @param index Field index
         * @return std::expected<T, std::string> Parsed value or error
         */
        template <CSVParsable T>
        std::expected<T, std::string> get(std::size_t index) const {
            if (index >= fields.size())
                return std::unexpected(
                    std::format("Field index {} out of range (row size={})",
                                index, fields.size()));

            return parse_field<T>(fields[index]);
        }

        /**
         * @brief Alias for `get<T>(index)`.
         */
        template <CSVParsable T>
        std::expected<T, std::string> as(const std::size_t index) const {
            return get<T>(index);
        }

        /**
         * @brief Get a typed field by column name.
         * @tparam T Type to parse
         * @param name Column name
         * @return std::expected<T, std::string> Parsed value or error
         */
        template <CSVParsable T>
        std::expected<T, std::string> get_by_name(
            const std::string_view name) const {
            if (!headers_ptr)
                return std::unexpected("No headers available for name lookup");

            const auto idx = index_of_name(name);
            if (!idx)
                return std::unexpected(
                    std::format("Column '{}' not found", std::string(name)));
            if (*idx >= fields.size())
                return std::unexpected(std::format(
                    "Column '{}' is missing in this row (row size={})",
                    std::string(name), fields.size()));

            return parse_field<T>(fields[*idx]);
        }

        /**
         * @brief Get a typed field by column name at compile-time.
         * @tparam T Type to parse
         * @tparam Name Column name as fixed_string
         * @return std::expected<T, std::string> Parsed value or error
         */
        template <CSVParsable T, fixed_string Name>
        std::expected<T, std::string> get_by_name_ct() const {
            if (!headers_ptr)
                return std::unexpected(
                    "No headers available for compile-time name lookup");

            constexpr auto name_sv = static_cast<std::string_view>(Name);
            const auto idx = index_of_name(name_sv);
            if (!idx)
                return std::unexpected(
                    std::format("Column '{}' not found", std::string(name_sv)));
            if (*idx >= fields.size())
                return std::unexpected(std::format(
                    "Column '{}' is missing in this row (row size={})",
                    std::string(name_sv), fields.size()));

            return parse_field<T>(fields[*idx]);
        }

        /**
         * @brief Attempt to get a typed field without throwing.
         * @tparam T Type to parse
         * @param index Field index
         * @return std::optional<T> Value if successfully parsed, otherwise
         * std::nullopt
         */
        template <CSVParsable T>
        std::optional<T> try_get(const std::size_t index) const {
            auto result = get<T>(index);
            return result ? std::optional{*result} : std::nullopt;
        }

        /**
         * @brief Get the headers pointer if available.
         * @return Pointer to vector of header names, or nullptr
         */
        [[nodiscard]] const std::vector<std::string>* get_headers_ptr()
            const noexcept {
            return headers_ptr;
        }

        /**
         * @brief Find the index of a column by name.
         * @param name Column name
         * @return int Index if found, -1 if not found or no headers
         */
        [[nodiscard]] std::optional<std::size_t> index_of_name(
            const std::string_view name) const noexcept {
            if (!headers_ptr) return std::nullopt;

            const auto& hdrs = *headers_ptr;
            const auto it = std::ranges::find(hdrs, name);
            if (it == hdrs.end()) return std::nullopt;

            return static_cast<std::size_t>(std::distance(hdrs.begin(), it));
        }

    private:
        field_span_t fields{};  ///< Span of field views
        const std::vector<std::string>* headers_ptr =
            nullptr;  ///< Optional headers
    };

    using RowPredicate = std::function<bool(const RowView&)>;

    /**
     * @brief Selects a column by name or index for filtering/comparison.
     */
    class ColumnSelector {
    public:
        explicit ColumnSelector(const std::string_view name_)
            : name(std::string(name_)) {}

        explicit ColumnSelector(const std::size_t index_, std::in_place_t)
            : has_index(true), index(index_) {}

        explicit ColumnSelector(fixed_string<1> /*dummy*/) = delete;

        /**
         * @brief Resolve column index from RowView.
         * @param rv RowView to resolve against
         * @return std::optional<std::size_t> Index if available
         */
        [[nodiscard]] std::optional<std::size_t> resolve_index(
            const RowView& rv) const noexcept {
            if (has_index) return index;
            return rv.index_of_name(name);
        }

        // Comparison helpers
        template <CSVParsable ValueT>
        RowPredicate cmp_eq(ValueT value) const {
            return make_comparator<ValueT>(std::move(value),
                                           std::equal_to<ValueT>{});
        }

        template <CSVParsable ValueT>
        RowPredicate cmp_ne(ValueT value) const {
            return make_comparator<ValueT>(std::move(value),
                                           std::not_equal_to<ValueT>{});
        }

        template <CSVParsable ValueT>
        RowPredicate cmp_lt(ValueT value) const {
            return make_comparator<ValueT>(std::move(value),
                                           std::less<ValueT>{});
        }

        template <CSVParsable ValueT>
        RowPredicate cmp_le(ValueT value) const {
            return make_comparator<ValueT>(std::move(value),
                                           std::less_equal<ValueT>{});
        }

        template <CSVParsable ValueT>
        RowPredicate cmp_gt(ValueT value) const {
            return make_comparator<ValueT>(std::move(value),
                                           std::greater<ValueT>{});
        }

        template <CSVParsable ValueT>
        RowPredicate cmp_ge(ValueT value) const {
            return make_comparator<ValueT>(std::move(value),
                                           std::greater_equal<ValueT>{});
        }

    private:
        std::string name;        ///< Column name if selected by name
        bool has_index = false;  ///< True if column was selected by index
        std::size_t index = 0;   ///< Column index

        template <CSVParsable ValueT, typename Comp>
            requires Comparator<ValueT, Comp>
        RowPredicate make_comparator(ValueT value, Comp cmp) const {
            return [sel = *this, value = std::move(value),
                    cmp](const RowView& rv) -> bool {
                const auto idx_opt = sel.resolve_index(rv);
                if (!idx_opt) return false;

                auto e = rv.get<ValueT>(*idx_opt);
                return e.has_value() ? cmp(*e, value) : false;
            };
        }
    };

    // Factory helpers
    inline ColumnSelector col(const std::string_view name) {
        return ColumnSelector(name);
    }
    inline ColumnSelector col_idx(const std::size_t idx) {
        return ColumnSelector(idx, std::in_place);
    }

    template <fixed_string Name>
    inline ColumnSelector col_ct() {
        return ColumnSelector(static_cast<std::string_view>(Name));
    }

    // Logical combinators for row predicates
    inline RowPredicate operator&&(RowPredicate a, RowPredicate b) {
        return [a = std::move(a), b = std::move(b)](const RowView& rv) {
            return a(rv) && b(rv);
        };
    }
    inline RowPredicate operator||(RowPredicate a, RowPredicate b) {
        return [a = std::move(a), b = std::move(b)](const RowView& rv) {
            return a(rv) || b(rv);
        };
    }
    inline RowPredicate operator!(RowPredicate a) {
        return [a = std::move(a)](const RowView& rv) { return !a(rv); };
    }
}  // namespace CSVReader
