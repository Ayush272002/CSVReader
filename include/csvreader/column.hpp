#pragma once

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include "stats.hpp"

namespace CSVReader {

    template <typename T>
    concept ColumnType =
        std::same_as<T, std::int64_t> || std::same_as<T, double> ||
        std::same_as<T, bool> || std::same_as<T, std::string>;

    template <typename T>
    concept NumericColumnType =
        ColumnType<T> && std::is_arithmetic_v<T> && !std::same_as<T, bool>;

    template <ColumnType T>
    class Column {
    public:
        using value_type = T;
        using storage_type =
            std::conditional_t<std::same_as<T, bool>, std::uint8_t, T>;

        Column() = default;

        explicit Column(std::string name) : name_(std::move(name)) {}

        Column(std::string name, std::vector<T> values)
            : name_(std::move(name)) {
            data_.reserve(values.size());
            for (auto&& v : values) data_.push_back(storage_type(std::move(v)));
            valid_.assign(data_.size(), 1);
        }

        Column(std::string name, std::vector<std::optional<T>> values)
            : name_(std::move(name)) {
            data_.reserve(values.size());
            valid_.reserve(values.size());
            for (auto&& v : values) {
                if (v)
                    push_back(std::move(*v));
                else
                    push_null();
            }
        }

        void push_back(T value) {
            data_.push_back(storage_type(std::move(value)));
            valid_.push_back(1);
        }

        /// @brief Reserve room for n values (like std::vector::reserve).
        void reserve(const std::size_t n) {
            data_.reserve(n);
            valid_.reserve(n);
        }

        /// @brief Number of values the column can hold without reallocating.
        [[nodiscard]] std::size_t capacity() const noexcept {
            return std::min(data_.capacity(), valid_.capacity());
        }

        void push_null() {
            data_.push_back(storage_type{});
            valid_.push_back(0);
            ++null_count_;
        }

        [[nodiscard]] std::size_t size() const noexcept { return data_.size(); }
        [[nodiscard]] bool empty() const noexcept { return data_.empty(); }
        /// @brief The name. On a temporary Column it is moved out instead.
        [[nodiscard]] const std::string& name() const& noexcept {
            return name_;
        }
        [[nodiscard]] std::string name() && noexcept {
            return std::move(name_);
        }
        const std::string& name() const&& = delete;

        [[nodiscard]] bool is_null(const std::size_t i) const noexcept {
            return i >= size() || valid_[i] == 0;
        }

        [[nodiscard]] std::size_t null_count() const noexcept {
            return null_count_;
        }

        [[nodiscard]] std::size_t count() const noexcept {
            return size() - null_count_;
        }

        [[nodiscard]] std::optional<T> operator[](const std::size_t i) const {
            if (is_null(i)) return std::nullopt;
            return T(data_[i]);
        }

        /**
         * @brief The values as one contiguous buffer (null slots hold
         * storage_type{}). On a temporary Column the buffer is moved out
         * instead, so nothing can point into a destroyed column.
         */
        [[nodiscard]] std::span<const storage_type> data() const& noexcept {
            return data_;
        }
        [[nodiscard]] std::vector<storage_type> data() && noexcept {
            return std::move(data_);
        }
        std::span<const storage_type> data() const&& = delete;

        /// @brief Lazy view of the non-null values. Not available on a
        /// temporary Column, because the view would outlive it.
        [[nodiscard]] auto values() const& {
            return std::views::iota(std::size_t{0}, size()) |
                   std::views::filter(
                       [this](const std::size_t i) { return valid_[i] != 0; }) |
                   std::views::transform(
                       [this](const std::size_t i) -> decltype(auto) {
                           if constexpr (std::same_as<T, bool>)
                               return data_[i] != 0;
                           else
                               return (data_[i]);
                       });
        }
        void values() && = delete;
        void values() const&& = delete;

        /// @throws std::overflow_error if an int64 sum overflows.
        [[nodiscard]] T sum() const
            requires NumericColumnType<T>
        {
            return stats::sum(values());
        }

        [[nodiscard]] std::optional<double> mean() const
            requires NumericColumnType<T>
        {
            return stats::mean(values());
        }

        [[nodiscard]] std::optional<double> std() const
            requires NumericColumnType<T>
        {
            return stats::std_dev(values());
        }

        [[nodiscard]] std::optional<T> min() const {
            return stats::min(values());
        }

        [[nodiscard]] std::optional<T> max() const {
            return stats::max(values());
        }

        /**
         * @brief Rows [start, start + count), clamped to the column size.
         */
        [[nodiscard]] Column slice(std::size_t start, std::size_t count) const {
            start = std::min(start, size());
            count = std::min(count, size() - start);
            Column out(name_);
            const auto first = static_cast<std::ptrdiff_t>(start);
            const auto last = static_cast<std::ptrdiff_t>(start + count);
            out.data_.assign(data_.begin() + first, data_.begin() + last);
            out.valid_.assign(valid_.begin() + first, valid_.begin() + last);
            out.null_count_ = static_cast<std::size_t>(
                std::ranges::count(out.valid_, std::uint8_t{0}));
            return out;
        }

        /**
         * @brief The given rows, in the given order (repeats allowed).
         * @throws std::out_of_range if a row index is past the end.
         */
        [[nodiscard]] Column take(std::span<const std::size_t> rows) const {
            Column out(name_);
            out.data_.reserve(rows.size());
            out.valid_.reserve(rows.size());
            for (const auto i : rows) {
                if (i >= size())
                    throw std::out_of_range("Column::take: row out of range");
                out.data_.push_back(data_[i]);
                out.valid_.push_back(valid_[i]);
                if (valid_[i] == 0) ++out.null_count_;
            }
            return out;
        }

        [[nodiscard]] std::vector<T> unique() const {
            std::vector<T> out;
            for (const auto& [v, n] : value_counts_in_order()) out.push_back(v);
            return out;
        }

        [[nodiscard]] std::vector<std::pair<T, std::size_t>> value_counts()
            const {
            auto out = value_counts_in_order();
            std::ranges::stable_sort(out, std::greater{},
                                     &std::pair<T, std::size_t>::second);
            return out;
        }

    private:
        std::vector<std::pair<T, std::size_t>> value_counts_in_order() const {
            std::vector<std::pair<T, std::size_t>> out;
            std::unordered_map<T, std::size_t> pos;
            for (std::size_t i = 0; i < size(); ++i) {
                if (!valid_[i]) continue;
                T v(data_[i]);
                if (auto it = pos.find(v); it != pos.end()) {
                    ++out[it->second].second;
                } else {
                    pos.emplace(v, out.size());
                    out.emplace_back(std::move(v), 1);
                }
            }
            return out;
        }

        std::string name_;
        std::vector<storage_type> data_;
        std::vector<std::uint8_t> valid_;
        std::size_t null_count_ = 0;
    };

    /// @brief A column of any supported type.
    using AnyColumn = std::variant<Column<std::int64_t>, Column<double>,
                                   Column<bool>, Column<std::string>>;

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

}  // namespace CSVReader
