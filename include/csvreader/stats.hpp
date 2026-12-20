#pragma once

#include <algorithm>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numeric>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

namespace CSVReader::stats {

    namespace detail {
        template <typename V>
        struct unwrap_optional {
            using type = V;
            static constexpr bool nullable = false;
        };

        template <typename V>
        struct unwrap_optional<std::optional<V>> {
            using type = V;
            static constexpr bool nullable = true;
        };
    }  // namespace detail

    template <typename R>
    using value_t =
        typename detail::unwrap_optional<std::ranges::range_value_t<R>>::type;

    template <typename R>
    concept OrderedRange =
        std::ranges::input_range<R> && std::totally_ordered<value_t<R>>;

    template <typename R>
    concept NumericRange =
        std::ranges::input_range<R> && std::is_arithmetic_v<value_t<R>> &&
        !std::same_as<value_t<R>, bool>;

    template <typename C>
    concept HasValues = requires(const C& c) {
        { c.values() } -> std::ranges::input_range;
    };

    template <typename T>
    using sum_t =
        std::conditional_t<std::is_integral_v<T>, std::int64_t, double>;

    namespace detail {
        template <typename R, typename F>
        constexpr void for_each_value(R&& r, F&& f) {
            constexpr bool nullable =
                unwrap_optional<std::ranges::range_value_t<R>>::nullable;
            for (auto&& v : r) {
                if constexpr (nullable) {
                    if (v) f(*v);
                } else {
                    f(v);
                }
            }
        }

        /**
         * @brief Add v to acc unless the result would not fit in int64.
         * @return false (acc unchanged) on overflow.
         */
        template <std::integral V>
        [[nodiscard]] constexpr bool checked_add(std::int64_t& acc,
                                                 const V v) noexcept {
            constexpr auto hi = std::numeric_limits<std::int64_t>::max();
            constexpr auto lo = std::numeric_limits<std::int64_t>::min();
            if constexpr (std::is_unsigned_v<V> &&
                          sizeof(V) >= sizeof(std::int64_t)) {
                if (v > static_cast<V>(hi)) return false;
            }
            const auto x = static_cast<std::int64_t>(v);
            if (x > 0 ? acc > hi - x : acc < lo - x) return false;
            acc += x;
            return true;
        }
    }  // namespace detail

    template <std::ranges::input_range R>
    [[nodiscard]] constexpr std::size_t count(R&& r) {
        std::size_t n = 0;
        detail::for_each_value(r, [&n](const auto&) { ++n; });
        return n;
    }

    /**
     * @brief Sum of the non-null values. Integers add up in int64, floating
     * point in double.
     * @throws std::overflow_error if an integer sum does not fit in int64.
     */
    template <NumericRange R>
    [[nodiscard]] constexpr sum_t<value_t<R>> sum(R&& r) {
        sum_t<value_t<R>> total{};
        detail::for_each_value(r, [&total](const auto& v) {
            if constexpr (std::is_integral_v<value_t<R>>) {
                if (!detail::checked_add(total, v))
                    throw std::overflow_error("stats::sum: int64 overflow");
            } else {
                total += v;
            }
        });
        return total;
    }

    /**
     * @brief Mean of the non-null values. Integers add up exactly in int64
     * and switch to double if the sum would overflow, so this never throws.
     */
    template <NumericRange R>
    [[nodiscard]] std::optional<double> mean(R&& r) {
        std::size_t n = 0;
        double total = 0.0;
        if constexpr (std::is_integral_v<value_t<R>>) {
            std::int64_t exact = 0;
            bool overflowed = false;
            detail::for_each_value(r, [&](const auto& v) {
                ++n;
                if (!overflowed) {
                    if (detail::checked_add(exact, v)) return;
                    overflowed = true;
                    total = static_cast<double>(exact);
                }
                total += static_cast<double>(v);
            });
            if (!overflowed) total = static_cast<double>(exact);
        } else {
            detail::for_each_value(r, [&](const auto& v) {
                total += static_cast<double>(v);
                ++n;
            });
        }
        if (n == 0) return std::nullopt;
        return total / static_cast<double>(n);
    }

    template <NumericRange R>
    [[nodiscard]] std::optional<double> median(R&& r) {
        std::vector<double> v;
        detail::for_each_value(
            r, [&v](const auto& x) { v.push_back(static_cast<double>(x)); });
        if (v.empty()) return std::nullopt;

        const auto mid = v.size() / 2;
        std::ranges::nth_element(v, v.begin() + mid);
        const double upper = v[mid];
        if (v.size() % 2 == 1) return upper;
        const double lower =
            *std::ranges::max_element(v.begin(), v.begin() + mid);
        return std::midpoint(lower, upper);
    }

    /**
     * @brief The q-th quantile (0 <= q <= 1) of the non-null values, with
     * linear interpolation between the two nearest values (the pandas and
     * numpy default). quantile(r, 0.5) equals median(r).
     * @throws std::invalid_argument if q is outside [0, 1] or NaN.
     */
    template <NumericRange R>
    [[nodiscard]] std::optional<double> quantile(R&& r, const double q) {
        if (!(q >= 0.0 && q <= 1.0))
            throw std::invalid_argument("stats::quantile: q must be in [0, 1]");
        std::vector<double> v;
        detail::for_each_value(
            r, [&v](const auto& x) { v.push_back(static_cast<double>(x)); });
        if (v.empty()) return std::nullopt;

        const double h = static_cast<double>(v.size() - 1) * q;
        const auto lo = static_cast<std::size_t>(h);
        const double frac = h - static_cast<double>(lo);
        std::ranges::nth_element(v,
                                 v.begin() + static_cast<std::ptrdiff_t>(lo));
        const double below = v[lo];
        if (frac == 0.0 || lo + 1 >= v.size()) return below;
        const double above = *std::ranges::min_element(
            v.begin() + static_cast<std::ptrdiff_t>(lo) + 1, v.end());
        return std::lerp(below, above, frac);
    }

    template <NumericRange R>
    [[nodiscard]] std::optional<double> variance(R&& r,
                                                 const std::size_t ddof = 1) {
        std::size_t n = 0;
        double m = 0.0;
        double m2 = 0.0;
        detail::for_each_value(r, [&](const auto& x) {
            ++n;
            const double d = static_cast<double>(x) - m;
            m += d / static_cast<double>(n);
            m2 += d * (static_cast<double>(x) - m);
        });
        if (n <= ddof) return std::nullopt;
        return m2 / static_cast<double>(n - ddof);
    }

    template <NumericRange R>
    [[nodiscard]] std::optional<double> std_dev(R&& r,
                                                const std::size_t ddof = 1) {
        const auto var = variance(std::forward<R>(r), ddof);
        if (!var) return std::nullopt;
        return std::sqrt(*var);
    }

    template <OrderedRange R>
    [[nodiscard]] std::optional<value_t<R>> min(R&& r) {
        std::optional<value_t<R>> best;
        detail::for_each_value(r, [&best](const auto& v) {
            if (!best || v < *best) best = v;
        });
        return best;
    }

    template <OrderedRange R>
    [[nodiscard]] std::optional<value_t<R>> max(R&& r) {
        std::optional<value_t<R>> best;
        detail::for_each_value(r, [&best](const auto& v) {
            if (!best || *best < v) best = v;
        });
        return best;
    }

    template <HasValues C>
    [[nodiscard]] std::size_t count(const C& c) {
        return count(c.values());
    }

    template <HasValues C>
        requires NumericRange<decltype(std::declval<const C&>().values())>
    [[nodiscard]] auto sum(const C& c) {
        return sum(c.values());
    }

    template <HasValues C>
        requires NumericRange<decltype(std::declval<const C&>().values())>
    [[nodiscard]] std::optional<double> mean(const C& c) {
        return mean(c.values());
    }

    template <HasValues C>
        requires NumericRange<decltype(std::declval<const C&>().values())>
    [[nodiscard]] std::optional<double> median(const C& c) {
        return median(c.values());
    }

    template <HasValues C>
        requires NumericRange<decltype(std::declval<const C&>().values())>
    [[nodiscard]] std::optional<double> quantile(const C& c, const double q) {
        return quantile(c.values(), q);
    }

    template <HasValues C>
        requires NumericRange<decltype(std::declval<const C&>().values())>
    [[nodiscard]] std::optional<double> variance(const C& c,
                                                 const std::size_t ddof = 1) {
        return variance(c.values(), ddof);
    }

    template <HasValues C>
        requires NumericRange<decltype(std::declval<const C&>().values())>
    [[nodiscard]] std::optional<double> std_dev(const C& c,
                                                const std::size_t ddof = 1) {
        return std_dev(c.values(), ddof);
    }

    template <HasValues C>
        requires OrderedRange<decltype(std::declval<const C&>().values())>
    [[nodiscard]] auto min(const C& c) {
        return min(c.values());
    }

    template <HasValues C>
        requires OrderedRange<decltype(std::declval<const C&>().values())>
    [[nodiscard]] auto max(const C& c) {
        return max(c.values());
    }

}  // namespace CSVReader::stats
