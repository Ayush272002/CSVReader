#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <system_error>

namespace CSVReader {

    /**
     * @brief Storage type of a column.
     *
     * Ordered as a widening lattice used by type inference:
     * Null < Bool, Null < Int64 < Double < String, Bool < String.
     * `Null` only exists during inference (no value seen yet); a finished
     * column never has dtype Null.
     */
    enum class DType : std::uint8_t { Null, Bool, Int64, Double, String };

    /**
     * @brief Cell values that parse as null by default.
     * The empty string is included, so an empty cell is null.
     */
    inline constexpr std::array<std::string_view, 7> default_null_tokens{
        "", "NA", "N/A", "NaN", "nan", "null", "NULL"};

    namespace detail {

        /// @brief True for the ASCII whitespace characters " \t\n\v\f\r".
        [[nodiscard]] constexpr bool is_space(const char c) noexcept {
            return c == ' ' || c == '\t' || c == '\n' || c == '\v' ||
                   c == '\f' || c == '\r';
        }

        /// @brief Remove leading whitespace.
        [[nodiscard]] constexpr std::string_view ltrim(
            std::string_view s) noexcept {
            while (!s.empty() && is_space(s.front())) s.remove_prefix(1);
            return s;
        }

        /// @brief Remove trailing whitespace.
        [[nodiscard]] constexpr std::string_view rtrim(
            std::string_view s) noexcept {
            while (!s.empty() && is_space(s.back())) s.remove_suffix(1);
            return s;
        }

        /// @brief Remove leading and trailing whitespace.
        [[nodiscard]] constexpr std::string_view trim(
            const std::string_view s) noexcept {
            return rtrim(ltrim(s));
        }

        /**
         * @brief True if the trimmed cell equals one of the null tokens.
         * Matching is exact (case-sensitive) after trimming.
         */
        [[nodiscard]] constexpr bool is_null_token(
            const std::string_view s,
            const std::span<const std::string_view> tokens =
                default_null_tokens) noexcept {
            const auto t = trim(s);
            return std::ranges::any_of(
                tokens, [t](const std::string_view tok) { return tok == t; });
        }

        /**
         * @brief Parse "true"/"True"/"TRUE"/"false"/"False"/"FALSE".
         * "0" and "1" are not booleans: they parse as Int64.
         */
        [[nodiscard]] constexpr std::optional<bool> parse_bool(
            const std::string_view s) noexcept {
            const auto t = trim(s);
            if (t == "true" || t == "True" || t == "TRUE") return true;
            if (t == "false" || t == "False" || t == "FALSE") return false;
            return std::nullopt;
        }

        /**
         * @brief Parse a whole (trimmed) cell as a base-10 int64.
         * Accepts one leading '+' or '-'. Rejects trailing characters and
         * out-of-range values.
         */
        [[nodiscard]] inline std::optional<std::int64_t> parse_int64(
            const std::string_view s) noexcept {
            auto t = trim(s);
            if (t.size() > 1 && t.front() == '+' && t[1] != '-')
                t.remove_prefix(1);
            if (t.empty()) return std::nullopt;

            std::int64_t value{};
            const auto* end = t.data() + t.size();
            const auto [ptr, ec] = std::from_chars(t.data(), end, value);
            if (ec != std::errc{} || ptr != end) return std::nullopt;
            return value;
        }

        /**
         * @brief Parse a whole (trimmed) cell as a double.
         * Accepts fixed and scientific notation and one leading '+' or '-'.
         * Rejects trailing characters, out-of-range values, and the
         * nan / inf spellings (those are left to the null tokens).
         */
        [[nodiscard]] inline std::optional<double> parse_double(
            const std::string_view s) noexcept {
            auto t = trim(s);
            if (t.size() > 1 && t.front() == '+' && t[1] != '-')
                t.remove_prefix(1);
            if (t.empty()) return std::nullopt;

            // from_chars accepts "nan" / "inf" / "infinity"; we do not.
            const auto body = (t.front() == '-') ? t.substr(1) : t;
            if (body.empty() ||
                !(std::isdigit(static_cast<unsigned char>(body.front())) ||
                  body.front() == '.'))
                return std::nullopt;

            double value{};
            const auto* end = t.data() + t.size();
            const auto [ptr, ec] = std::from_chars(t.data(), end, value,
                                                   std::chars_format::general);
            if (ec != std::errc{} || ptr != end) return std::nullopt;
            return value;
        }

        /**
         * @brief Narrowest type a single non-null cell fits in:
         * Bool, then Int64, then Double, else String.
         * Call is_null_token() first; this never returns DType::Null.
         */
        [[nodiscard]] inline DType detect_type(
            const std::string_view s) noexcept {
            if (parse_bool(s)) return DType::Bool;
            if (parse_int64(s)) return DType::Int64;
            if (parse_double(s)) return DType::Double;
            return DType::String;
        }

        /**
         * @brief Smallest type that holds values of both a and b.
         * Null is the identity. Int64 + Double -> Double.
         * Bool mixed with a number -> String. Anything + String -> String.
         */
        [[nodiscard]] constexpr DType promote(const DType a,
                                              const DType b) noexcept {
            if (a == b) return a;
            if (a == DType::Null) return b;
            if (b == DType::Null) return a;
            if (a == DType::String || b == DType::String) return DType::String;
            if (a == DType::Bool || b == DType::Bool) return DType::String;
            return DType::Double;  // the only pair left is Int64 + Double
        }

        /**
         * @brief Infer one column's type from sample cells.
         * Null cells are skipped. An all-null (or empty) sample is String.
         * Stops early once String is reached.
         */
        [[nodiscard]] inline DType infer_type(
            const std::span<const std::string_view> samples,
            const std::span<const std::string_view> null_tokens =
                default_null_tokens) noexcept {
            auto result = DType::Null;
            for (const auto cell : samples) {
                if (is_null_token(cell, null_tokens)) continue;
                result = promote(result, detect_type(cell));
                if (result == DType::String) break;
            }
            return result == DType::Null ? DType::String : result;
        }

    }  // namespace detail
}  // namespace CSVReader
