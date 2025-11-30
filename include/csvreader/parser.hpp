#pragma once
#include <charconv>
#include <concepts>
#include <fstream>
#include <string>
#include <string_view>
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
     * @return T Parsed value.
     * @throws std::runtime_error if parsing fails or type is unsupported.
     */
    template <CSVParsable T>
    T parse_field(std::string_view field) {
        if constexpr (std::same_as<T, std::string>) {
            return std::string(field);
        } else if constexpr (std::integral<T>) {
            T value{};
            auto [ptr, ec] = std::from_chars(
                field.data(), field.data() + field.size(), value);
            if (ec != std::errc())
                throw std::runtime_error("CSV parse error: " +
                                         std::string(field));
            return value;
        } else if constexpr (std::floating_point<T>) {
            try {
                return static_cast<T>(std::stod(std::string(field)));
            } catch (...) {
                throw std::runtime_error("CSV parse error (float): " +
                                         std::string(field));
            }
        }

        throw std::runtime_error("Unsupported type for CSV parsing");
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
         */
        std::string_view operator[](const std::size_t index) const {
            return fields[index];
        }

        /**
         * @brief Convert a field to a specific type.
         * @tparam T Type to convert to.
         * @param index Field index.
         * @return T Parsed value.
         */
        template <CSVParsable T>
        T as(const std::size_t index) const {
            return parse_field<T>(fields[index]);
        }

        /**
         * @brief Get number of fields in this row.
         * @return std::size_t Number of fields.
         */
        [[nodiscard]] std::size_t size() const { return fields.size(); }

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
        const std::vector<std::string>& headers() const { return headers_; }

        /**
         * @brief Parse a row into a tuple of types.
         * @tparam Ts Types of columns to parse.
         * @return std::tuple<Ts...> Parsed row values.
         * @throws std::runtime_error if parsing fails or column count
         * mismatches.
         */
        template <CSVParsable... Ts>
        std::tuple<Ts...> parse_row() {
            std::string line;
            if (!std::getline(file, line))
                throw std::runtime_error("End of CSV file");

            auto fields = split_line(line);

            if (fields.size() != sizeof...(Ts))
                throw std::runtime_error(
                    "CSV row does not match template types");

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
         */
        void read_header() {
            std::string line;
            if (std::getline(file, line)) headers_ = split_line(line);
        }

        /**
         * @brief Parse a vector of strings into a tuple of types.
         * @tparam Ts Types of tuple elements.
         * @tparam Is Indices for tuple expansion.
         * @param fields Vector of string fields.
         * @param _ Index sequence.
         * @return std::tuple<Ts...> Parsed tuple.
         */
        template <CSVParsable... Ts, std::size_t... Is>
        std::tuple<Ts...> parse_tuple(const std::vector<std::string>& fields,
                                      std::index_sequence<Is...>) {
            return std::tuple<Ts...>{parse_field<Ts>(fields[Is])...};
        }
    };
}  // namespace CSVReader
