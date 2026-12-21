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
         * @brief Exact 128-bit two's-complement integer accumulator built
         * from two uint64 words, so it works on every compiler (no __int128).
         * Sums of int64 / uint64 values cannot overflow it in practice
         * (that would take 2^64 additions).
         */
        class Int128Sum {
        public:
            template <std::integral V>
            constexpr void add(const V v) noexcept {
                const auto old = lo_;
                if constexpr (std::is_signed_v<V>) {
                    const auto x = static_cast<std::int64_t>(v);
                    lo_ += static_cast<std::uint64_t>(x);
                    hi_ += (x < 0 ? ~std::uint64_t{0} : 0) + (lo_ < old);
                } else {
                    lo_ += static_cast<std::uint64_t>(v);
                    hi_ += (lo_ < old);
                }
            }

            /// @brief True if the total fits in int64.
            [[nodiscard]] constexpr bool fits_int64() const noexcept {
                return hi_ == ((lo_ >> 63) != 0 ? ~std::uint64_t{0} : 0);
            }

            /// @brief The total; only meaningful when fits_int64().
            [[nodiscard]] constexpr std::int64_t to_int64() const noexcept {
                return static_cast<std::int64_t>(lo_);
            }

            /// @brief The total, rounded to the nearest double.
            [[nodiscard]] constexpr double to_double() const noexcept {
                constexpr double two64 = 18446744073709551616.0;
                if ((hi_ >> 63) == 0)
                    return static_cast<double>(hi_) * two64 +
                           static_cast<double>(lo_);
                const auto nlo = ~lo_ + 1;
                const auto nhi = ~hi_ + (nlo == 0 ? 1 : 0);
                return -(static_cast<double>(nhi) * two64 +
                         static_cast<double>(nlo));
            }

        private:
            std::uint64_t lo_ = 0;
            std::uint64_t hi_ = 0;
        };
    }  // namespace detail

    template <std::ranges::input_range R>
    [[nodiscard]] constexpr std::size_t count(R&& r) {
        std::size_t n = 0;
        detail::for_each_value(r, [&n](const auto&) { ++n; });
        return n;
    }

    /**
     * @brief Sum of the non-null values. Integers are added exactly (in 128
     * bits, so the order of values does not matter) and returned as int64;
     * floating point is added in double.
     * @throws std::overflow_error if an integer total does not fit in int64.
     */
    template <NumericRange R>
    [[nodiscard]] constexpr sum_t<value_t<R>> sum(R&& r) {
        if constexpr (std::is_integral_v<value_t<R>>) {
            detail::Int128Sum total;
            detail::for_each_value(r,
                                   [&total](const auto& v) { total.add(v); });
            if (!total.fits_int64())
                throw std::overflow_error("stats::sum: int64 overflow");
            return total.to_int64();
        } else {
            double total = 0.0;
            detail::for_each_value(r, [&total](const auto& v) {
                total += static_cast<double>(v);
            });
            return total;
        }
    }

    /**
     * @brief Mean of the non-null values. Integers are added exactly in 128
     * bits and divided once at the end, so this never throws and does not
     * depend on the order of values.
     */
    template <NumericRange R>
    [[nodiscard]] std::optional<double> mean(R&& r) {
        std::size_t n = 0;
        double total = 0.0;
        if constexpr (std::is_integral_v<value_t<R>>) {
            detail::Int128Sum exact;
            detail::for_each_value(r, [&](const auto& v) {
                exact.add(v);
                ++n;
            });
            total = exact.to_double();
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
        const auto mid_it = v.begin() + static_cast<std::ptrdiff_t>(mid);
        std::ranges::nth_element(v, mid_it);
        const double upper = v[mid];
        if (v.size() % 2 == 1) return upper;
        const double lower = *std::ranges::max_element(v.begin(), mid_it);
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
