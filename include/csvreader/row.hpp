#pragma once

#include <algorithm>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <functional>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "column.hpp"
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

    class RowPredicate;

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

        /**
         * @brief Resolve the column index against a list of column names.
         * A name selects its first match; an index must be in range.
         */
        [[nodiscard]] std::optional<std::size_t> resolve_index(
            const std::span<const std::string> names) const noexcept {
            if (has_index) {
                if (index < names.size()) return index;
                return std::nullopt;
            }
            const auto it = std::ranges::find(names, name);
            if (it == names.end()) return std::nullopt;
            return static_cast<std::size_t>(std::distance(names.begin(), it));
        }

        // Comparison helpers
        template <CSVParsable ValueT>
        RowPredicate cmp_eq(ValueT value) const;
        template <CSVParsable ValueT>
        RowPredicate cmp_ne(ValueT value) const;
        template <CSVParsable ValueT>
        RowPredicate cmp_lt(ValueT value) const;
        template <CSVParsable ValueT>
        RowPredicate cmp_le(ValueT value) const;
        template <CSVParsable ValueT>
        RowPredicate cmp_gt(ValueT value) const;
        template <CSVParsable ValueT>
        RowPredicate cmp_ge(ValueT value) const;

    private:
        std::string name;        ///< Column name if selected by name
        bool has_index = false;  ///< True if column was selected by index
        std::size_t index = 0;   ///< Column index

        template <CSVParsable ValueT, typename Comp>
            requires Comparator<ValueT, Comp>
        RowPredicate make_comparator(ValueT value, Comp cmp) const;
    };

    namespace detail {

        /**
         * @brief One column comparison, evaluable on a single RowView or on a
         * whole typed column at once (with identical results).
         */
        class Comparison {
        public:
            explicit Comparison(ColumnSelector selector)
                : selector_(std::move(selector)) {}
            Comparison(const Comparison&) = delete;
            Comparison& operator=(const Comparison&) = delete;
            virtual ~Comparison() = default;

            [[nodiscard]] const ColumnSelector& selector() const noexcept {
                return selector_;
            }

            [[nodiscard]] virtual bool on_row(const RowView& rv) const = 0;

            /// @brief Set out[i] to 1 where row i matches, else 0.
            virtual void on_column(const AnyColumn& column,
                                   std::vector<std::uint8_t>& out) const = 0;

        private:
            ColumnSelector selector_;
        };

        struct PredicateNode;
        using PredicatePtr = std::shared_ptr<const PredicateNode>;

        struct OpaqueNode {
            std::function<bool(const RowView&)> fn;
        };
        struct CompareNode {
            std::shared_ptr<const Comparison> comparison;
        };
        struct AndNode {
            PredicatePtr lhs;
            PredicatePtr rhs;
        };
        struct OrNode {
            PredicatePtr lhs;
            PredicatePtr rhs;
        };
        struct NotNode {
            PredicatePtr operand;
        };

        struct PredicateNode {
            std::variant<OpaqueNode, CompareNode, AndNode, OrNode, NotNode>
                node;
        };

        [[nodiscard]] inline bool evaluate_row(const PredicatePtr& p,
                                               const RowView& rv) {
            if (!p) throw std::bad_function_call();
            return std::visit(
                [&rv](const auto& n) -> bool {
                    using N = std::decay_t<decltype(n)>;
                    if constexpr (std::same_as<N, OpaqueNode>)
                        return n.fn(rv);
                    else if constexpr (std::same_as<N, CompareNode>)
                        return n.comparison->on_row(rv);
                    else if constexpr (std::same_as<N, AndNode>)
                        return evaluate_row(n.lhs, rv) &&
                               evaluate_row(n.rhs, rv);
                    else if constexpr (std::same_as<N, OrNode>)
                        return evaluate_row(n.lhs, rv) ||
                               evaluate_row(n.rhs, rv);
                    else
                        return !evaluate_row(n.operand, rv);
                },
                p->node);
        }

        /// @brief True if the predicate has no hand-written (opaque) parts.
        [[nodiscard]] inline bool is_structured(const PredicatePtr& p) {
            if (!p) return false;
            return std::visit(
                [](const auto& n) -> bool {
                    using N = std::decay_t<decltype(n)>;
                    if constexpr (std::same_as<N, OpaqueNode>)
                        return false;
                    else if constexpr (std::same_as<N, CompareNode>)
                        return true;
                    else if constexpr (std::same_as<N, NotNode>)
                        return is_structured(n.operand);
                    else
                        return is_structured(n.lhs) && is_structured(n.rhs);
                },
                p->node);
        }

        template <typename V>
        concept PlainInteger =
            std::integral<V> && !std::same_as<V, bool> &&
            !std::same_as<V, char> && !std::same_as<V, signed char> &&
            !std::same_as<V, unsigned char> && !std::same_as<V, wchar_t> &&
            !std::same_as<V, char8_t> && !std::same_as<V, char16_t> &&
            !std::same_as<V, char32_t>;

        template <CSVParsable V, typename Comp>
        class ComparisonImpl final : public Comparison {
        public:
            ComparisonImpl(ColumnSelector selector, V value, Comp cmp)
                : Comparison(std::move(selector)),
                  value_(std::move(value)),
                  cmp_(std::move(cmp)) {}

            [[nodiscard]] bool on_row(const RowView& rv) const override {
                const auto idx = selector().resolve_index(rv);
                if (!idx) return false;
                const auto e = rv.get<V>(*idx);
                return e.has_value() ? cmp_(*e, value_) : false;
            }

            void on_column(const AnyColumn& column,
                           std::vector<std::uint8_t>& out) const override {
                std::visit(
                    [&]<typename T>(const Column<T>& c) {
                        const auto n = c.size();
                        out.assign(n, 0);
                        const auto data = c.data();
                        const auto text_path = [&] {
                            for (std::size_t i = 0; i < n; ++i) {
                                const auto text = cell_text(column, i);
                                if (!text) continue;
                                const auto parsed = parse_field<V>(*text);
                                out[i] =
                                    parsed && cmp_(*parsed, value_) ? 1 : 0;
                            }
                        };
                        if constexpr (std::same_as<T, std::int64_t> &&
                                      PlainInteger<V>) {
                            for (std::size_t i = 0; i < n; ++i)
                                out[i] = !c.is_null(i) &&
                                                 std::in_range<V>(data[i]) &&
                                                 cmp_(static_cast<V>(data[i]),
                                                      value_)
                                             ? 1
                                             : 0;
                        } else if constexpr (std::same_as<T, std::int64_t> &&
                                             std::floating_point<V>) {
                            for (std::size_t i = 0; i < n; ++i)
                                out[i] = !c.is_null(i) &&
                                                 cmp_(static_cast<V>(data[i]),
                                                      value_)
                                             ? 1
                                             : 0;
                        } else if constexpr (std::same_as<T, double> &&
                                             std::same_as<V, double>) {
                            for (std::size_t i = 0; i < n; ++i)
                                out[i] = !c.is_null(i) && cmp_(data[i], value_)
                                             ? 1
                                             : 0;
                        } else if constexpr (std::same_as<T, double> &&
                                             std::integral<V>) {
                        } else if constexpr (std::same_as<T, bool> &&
                                             std::same_as<V, std::string>) {
                            const std::string yes = "true";
                            const std::string no = "false";
                            for (std::size_t i = 0; i < n; ++i)
                                out[i] = !c.is_null(i) &&
                                                 cmp_(data[i] != 0 ? yes : no,
                                                      value_)
                                             ? 1
                                             : 0;
                        } else if constexpr (std::same_as<T, bool>) {
                        } else if constexpr (std::same_as<T, std::string> &&
                                             std::same_as<V, std::string>) {
                            for (std::size_t i = 0; i < n; ++i)
                                out[i] = !c.is_null(i) && cmp_(data[i], value_)
                                             ? 1
                                             : 0;
                        } else if constexpr (std::same_as<T, std::string>) {
                            for (std::size_t i = 0; i < n; ++i) {
                                if (c.is_null(i)) continue;
                                const auto parsed = parse_field<V>(data[i]);
                                out[i] =
                                    parsed && cmp_(*parsed, value_) ? 1 : 0;
                            }
                        } else {
                            text_path();
                        }
                    },
                    column);
            }

        private:
            V value_;
            Comp cmp_;
        };

    }  // namespace detail

    /**
     * @brief A condition on a row, used by DataFrame::filter().
     *
     * Built from col() / col_idx() / col_ct<>() comparisons and combined with
     * &&, || and !, a predicate keeps a structured form that filter()
     * evaluates directly on typed columns. Any callable taking a RowView can
     * also be used; such predicates are evaluated row by row.
     */
    class RowPredicate {
    public:
        RowPredicate() = default;

        /// @brief Wrap any callable bool(const RowView&).
        template <typename F>
            requires(!std::same_as<std::remove_cvref_t<F>, RowPredicate> &&
                     std::is_invocable_r_v<bool, F&, const RowView&>)
        RowPredicate(F fn)  // NOLINT(google-explicit-constructor)
            : node_(std::make_shared<const detail::PredicateNode>(
                  detail::PredicateNode{detail::OpaqueNode{
                      std::function<bool(const RowView&)>(std::move(fn))}})) {}

        explicit RowPredicate(detail::PredicatePtr node) noexcept
            : node_(std::move(node)) {}

        /// @brief Evaluate on one row; throws std::bad_function_call if empty.
        bool operator()(const RowView& rv) const {
            return detail::evaluate_row(node_, rv);
        }

        /// @brief False for a default-constructed (empty) predicate.
        explicit operator bool() const noexcept { return node_ != nullptr; }

        /// @brief True if filter() can evaluate this on typed columns.
        [[nodiscard]] bool is_structured() const {
            return detail::is_structured(node_);
        }

        [[nodiscard]] const detail::PredicatePtr& node() const noexcept {
            return node_;
        }

    private:
        detail::PredicatePtr node_;
    };

    template <CSVParsable ValueT, typename Comp>
        requires Comparator<ValueT, Comp>
    RowPredicate ColumnSelector::make_comparator(ValueT value, Comp cmp) const {
        return RowPredicate(std::make_shared<const detail::PredicateNode>(
            detail::PredicateNode{detail::CompareNode{
                std::make_shared<const detail::ComparisonImpl<ValueT, Comp>>(
                    *this, std::move(value), std::move(cmp))}}));
    }

    template <CSVParsable ValueT>
    RowPredicate ColumnSelector::cmp_eq(ValueT value) const {
        return make_comparator<ValueT>(std::move(value),
                                       std::equal_to<ValueT>{});
    }

    template <CSVParsable ValueT>
    RowPredicate ColumnSelector::cmp_ne(ValueT value) const {
        return make_comparator<ValueT>(std::move(value),
                                       std::not_equal_to<ValueT>{});
    }

    template <CSVParsable ValueT>
    RowPredicate ColumnSelector::cmp_lt(ValueT value) const {
        return make_comparator<ValueT>(std::move(value), std::less<ValueT>{});
    }

    template <CSVParsable ValueT>
    RowPredicate ColumnSelector::cmp_le(ValueT value) const {
        return make_comparator<ValueT>(std::move(value),
                                       std::less_equal<ValueT>{});
    }

    template <CSVParsable ValueT>
    RowPredicate ColumnSelector::cmp_gt(ValueT value) const {
        return make_comparator<ValueT>(std::move(value),
                                       std::greater<ValueT>{});
    }

    template <CSVParsable ValueT>
    RowPredicate ColumnSelector::cmp_ge(ValueT value) const {
        return make_comparator<ValueT>(std::move(value),
                                       std::greater_equal<ValueT>{});
    }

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
        return RowPredicate(std::make_shared<const detail::PredicateNode>(
            detail::PredicateNode{detail::AndNode{a.node(), b.node()}}));
    }
    inline RowPredicate operator||(RowPredicate a, RowPredicate b) {
        return RowPredicate(std::make_shared<const detail::PredicateNode>(
            detail::PredicateNode{detail::OrNode{a.node(), b.node()}}));
    }
    inline RowPredicate operator!(RowPredicate a) {
        return RowPredicate(std::make_shared<const detail::PredicateNode>(
            detail::PredicateNode{detail::NotNode{a.node()}}));
    }
}  // namespace CSVReader
