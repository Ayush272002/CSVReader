#pragma once

#include <algorithm>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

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

        [[nodiscard]] T sum() const
            requires NumericColumnType<T>
        {
            T total{};
            for (std::size_t i = 0; i < size(); ++i)
                if (valid_[i]) total += data_[i];
            return total;
        }

        [[nodiscard]] std::optional<double> mean() const
            requires NumericColumnType<T>
        {
            if (count() == 0) return std::nullopt;
            return static_cast<double>(sum()) / static_cast<double>(count());
        }

        [[nodiscard]] std::optional<double> std() const
            requires NumericColumnType<T>
        {
            if (count() < 2) return std::nullopt;
            const double m = *mean();
            double acc = 0.0;
            for (std::size_t i = 0; i < size(); ++i) {
                if (!valid_[i]) continue;
                const double d = static_cast<double>(data_[i]) - m;
                acc += d * d;
            }
            return std::sqrt(acc / static_cast<double>(count() - 1));
        }

        [[nodiscard]] std::optional<T> min() const {
            std::optional<T> best;
            for (std::size_t i = 0; i < size(); ++i)
                if (valid_[i] && (!best || T(data_[i]) < *best))
                    best = T(data_[i]);
            return best;
        }

        [[nodiscard]] std::optional<T> max() const {
            std::optional<T> best;
            for (std::size_t i = 0; i < size(); ++i)
                if (valid_[i] && (!best || *best < T(data_[i])))
                    best = T(data_[i]);
            return best;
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
