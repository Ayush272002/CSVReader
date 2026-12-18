#pragma once

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>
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

        void push_null() {
            data_.push_back(storage_type{});
            valid_.push_back(0);
            ++null_count_;
        }

        [[nodiscard]] std::size_t size() const noexcept { return data_.size(); }
        [[nodiscard]] bool empty() const noexcept { return data_.empty(); }
        [[nodiscard]] const std::string& name() const noexcept { return name_; }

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

        [[nodiscard]] std::span<const storage_type> data() const noexcept {
            return data_;
        }

        [[nodiscard]] auto values() const {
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

}  // namespace CSVReader
