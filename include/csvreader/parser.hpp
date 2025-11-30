#pragma once
#include <charconv>
#include <concepts>
#include <expected>
#include <format>
#include <fstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace CSVReader {
    /**
     * @brief Concept for types that can be parsed from CSV.
     * Supports integral types, floating point types, and std::string.
     */
    template <typename T>
    concept CSVParsable = std::integral<T> || std::floating_point<T> ||
                          std::same_as<T, std::string>;

    /**
     * @brief Parse a single CSV field into a type T.
     *
     * @tparam T Type to parse (must satisfy CSVParsable concept).
     * @param field Field string to parse.
     * @return std::expected<T, std::string> Parsed value or error message on
     * failure.
     */
    template <CSVParsable T>
    std::expected<T, std::string> parse_field(std::string_view field) {
        if constexpr (std::same_as<T, std::string>) {
            return std::string(field);
        } else if constexpr (std::integral<T> || std::floating_point<T>) {
            T value{};
            auto [ptr, ec] = std::from_chars(
                field.data(), field.data() + field.size(), value);
            if (ec != std::errc())
                return std::unexpected(
                    std::format("CSV parse error: {}", field));
            return value;
        }

        std::unreachable();
    }

    /**
     * @brief Represents a single row in a CSV file.
     * Provides access to fields via index and typed conversion.
     */
    class CSVRow {
    public:
        CSVRow() = default;

        /**
         * @brief Construct a CSVRow from a vector of strings.
         * @param storage_ Storage of field strings.
         */
        explicit CSVRow(std::vector<std::string>&& storage_)
            : storage(std::move(storage_)) {
            fields.reserve(storage.size());
            for (auto& s : storage) fields.emplace_back(s);
        }

        /**
         * @brief Access a field by index as string_view.
         * @param index Field index.
         * @return std::string_view Field value.
         * @throws std::out_of_range If index >= number of fields.
         */
        std::string_view operator[](const std::size_t index) const {
            return fields.at(index);
        }

        /**
         * @brief Convert a field to a specific type.
         * @tparam T Type to convert the field to (must satisfy CSVParsable).
         * @param index Index of the field.
         * @return std::expected<T, std::string> Parsed value or error message.
         */
        template <CSVParsable T>
        std::expected<T, std::string> as(const std::size_t index) const {
            if (index >= fields.size()) {
                return std::unexpected(
                    std::format("Field index {} out of range", index));
            }

            return parse_field<T>(fields[index]);
        }

        /**
         * @brief Get number of fields in this row.
         * @return std::size_t Number of fields.
         */
        [[nodiscard]] std::size_t size() const noexcept {
            return fields.size();
        }

        /**
         * @brief Access all fields as string_views.
         * @return const std::vector<std::string_view>& Vector of fields.
         */
        [[nodiscard]] const std::vector<std::string_view>& raw_fields()
            const noexcept {
            return fields;
        }

    private:
        std::vector<std::string_view> fields;  ///< Views into storage.
        std::vector<std::string> storage;      ///< Actual string storage.
    };

    /**
     * @brief CSV parser class template.
     * Provides typed row parsing, header access, and quoted-field handling.
     *
     * @tparam Delim Field delimiter (default ',').
     * @tparam Header Whether the CSV file contains a header row (default true).
     */
    template <char Delim = ',', bool Header = true>
    class CSVParser {
    public:
        /**
         * @brief Construct a CSVParser.
         * Opens the file and optionally reads the header.
         * @param fileName Path to the CSV file.
         * @throws std::runtime_error if the file cannot be opened.
         */
        explicit CSVParser(std::string_view fileName) : file(fileName.data()) {
            if (!file.is_open())
                throw std::runtime_error("Cannot open CSV file");
            if constexpr (Header) read_header();
        }

        /**
         * @brief Get the CSV headers.
         * Only valid if Header=true.
         * @return const std::vector<std::string>& Vector of header strings.
         */
        [[nodiscard]] const std::vector<std::string>& headers() const {
            return headers_;
        }

        /**
         * @brief Read the next row from the CSV file.
         * @return std::optional<CSVRow> CSVRow on success, std::nullopt at EOF.
         */
        std::optional<CSVRow> read_row() {
            std::string line;
            if (!std::getline(file, line)) return std::nullopt;

            auto fields = split_line(line);
            return CSVRow(std::move(fields));
        }

        /**
         * @brief Parse a row into a tuple of types.
         * @tparam Ts Types of columns to parse.
         * @return std::expected<std::tuple<Ts...>, std::string> Parsed row or
         * error.
         */
        template <CSVParsable... Ts>
        std::expected<std::tuple<Ts...>, std::string> parse_row() {
            std::string line;
            if (!std::getline(file, line))
                return std::unexpected("End of CSV file");

            auto fields = split_line(line);

            if (fields.size() != sizeof...(Ts))
                return std::unexpected(
                    std::format("CSV row has {} fields but expected {}",
                                fields.size(), sizeof...(Ts)));

            return parse_tuple<Ts...>(
                fields, std::make_index_sequence<sizeof...(Ts)>{});
        }

        /**
         * @brief Split a CSV line into fields.
         * Handles quoted fields and escaped quotes.
         * @param line CSV line to split.
         * @return std::vector<std::string> Fields.
         */
        static std::vector<std::string> split_line(
            const std::string_view line) {
            std::vector<std::string> result;
            std::string field;
            bool in_quotes = false;

            for (size_t i = 0; i < line.size(); ++i) {
                char c = line[i];

                if (c == '"') {
                    if (in_quotes) {
                        if (i + 1 < line.size() && line[i + 1] == '"') {
                            field.push_back('"');
                            i++;
                        } else {
                            in_quotes = false;
                        }
                    } else {
                        in_quotes = true;
                    }
                } else if (c == Delim && !in_quotes) {
                    result.push_back(field);
                    field.clear();
                } else {
                    field.push_back(c);
                }
            }

            result.push_back(field);
            return result;
        }

    private:
        std::ifstream file;                 ///< Input file stream
        std::vector<std::string> headers_;  ///< Input file stream

        /**
         * @brief Read the header row into headers_.
         * Only called if Header = true.
         */
        void read_header() {
            std::string line;
            if (std::getline(file, line)) headers_ = split_line(line);
        }

        /**
         * @brief Parse a vector of strings into a tuple of types.
         * @tparam Ts Types of tuple elements.
         * @tparam Is Indices for tuple expansion.
         * @param fields Span of string fields.
         * @param _ Index sequence.
         * @return std::expected<std::tuple<Ts...>, std::string> Parsed tuple or
         * error.
         */
        template <CSVParsable... Ts, std::size_t... Is>
        std::expected<std::tuple<Ts...>, std::string> parse_tuple(
            const std::vector<std::string>& fields,
            std::index_sequence<Is...>) {
            // Parse each field and check for errors
            std::tuple<std::expected<Ts, std::string>...> results{
                parse_field<Ts>(fields[Is])...};

            bool has_error = false;
            std::string error_msg;

            auto check_error = [&]<std::size_t I>() {
                if (!std::get<I>(results).has_value() && !has_error) {
                    has_error = true;
                    error_msg = std::format("Error parsing field {}: {}", I,
                                            std::get<I>(results).error());
                }
            };

            (check_error.template operator()<Is>(), ...);

            if (has_error) return std::unexpected(error_msg);

            return std::tuple<Ts...>{std::move(*std::get<Is>(results))...};
        }
    };
}  // namespace CSVReader
