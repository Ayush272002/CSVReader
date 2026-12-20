#pragma once
#include <array>
#include <charconv>
#include <concepts>
#include <cstddef>
#include <expected>
#include <format>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <streambuf>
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
     * @param field Field string to parse. A default-constructed string_view
     * (null data pointer) stands for a null value and never parses; "" is an
     * ordinary empty field.
     * @return std::expected<T, std::string> Parsed value or error message on
     * failure.
     */
    template <CSVParsable T>
    std::expected<T, std::string> parse_field(std::string_view field) {
        if (field.data() == nullptr)
            return std::unexpected(std::string("CSV parse error: null field"));
        if constexpr (std::same_as<T, std::string>) {
            return std::string(field);
        } else if constexpr (std::integral<T> || std::floating_point<T>) {
            T value{};
            const auto* end = field.data() + field.size();
            auto [ptr, ec] = std::from_chars(field.data(), end, value);
            if (ec != std::errc() || ptr != end)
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
            rebuild_fields();
        }

        /**
         * @brief Copy a row. The views are rebuilt so they point into this
         * row's own storage, not the source's.
         */
        CSVRow(const CSVRow& other) : storage(other.storage) {
            rebuild_fields();
        }

        CSVRow& operator=(const CSVRow& other) {
            if (this != &other) {
                storage = other.storage;
                rebuild_fields();
            }
            return *this;
        }

        /**
         * @brief Moving a vector keeps its strings in place, so the views
         * stay valid.
         */
        CSVRow(CSVRow&&) noexcept = default;
        CSVRow& operator=(CSVRow&&) noexcept = default;

        ~CSVRow() = default;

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
        void rebuild_fields() {
            fields.clear();
            fields.reserve(storage.size());
            for (const auto& str : storage) fields.emplace_back(str);
        }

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
         * Opens the file in binary mode, skips a UTF-8 byte order mark and
         * optionally reads the header.
         * @param fileName Path to the CSV file.
         * @throws std::runtime_error if the file cannot be opened.
         */
        explicit CSVParser(std::string_view fileName)
            : file(std::string(fileName), std::ios::binary) {
            if (!file.is_open())
                throw std::runtime_error("Cannot open CSV file");
            skip_bom();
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
         * Rows end at \n, \r\n or \r outside quotes; blank lines are
         * skipped.
         * @return std::optional<CSVRow> CSVRow on success, std::nullopt at EOF.
         */
        std::optional<CSVRow> read_row() {
            std::vector<std::string> fields;
            if (!read_record(fields)) return std::nullopt;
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
            std::vector<std::string> fields;
            if (!read_record(fields)) return std::unexpected("End of CSV file");

            if (fields.size() != sizeof...(Ts))
                return std::unexpected(
                    std::format("CSV row has {} fields but expected {}",
                                fields.size(), sizeof...(Ts)));

            return parse_tuple<Ts...>(
                fields, std::make_index_sequence<sizeof...(Ts)>{});
        }

        /**
         * @brief Split a single CSV line into fields.
         * Handles quoted fields and escaped quotes. Line break characters
         * have no special meaning here: the whole input is one record.
         * @param line CSV line to split.
         * @return std::vector<std::string> Fields.
         */
        static std::vector<std::string> split_line(
            const std::string_view line) {
            StringSource src{line};
            std::vector<std::string> result;
            if (parse_record(src, result, false) == RecordStatus::Eof)
                result.emplace_back();
            return result;
        }

    private:
        std::ifstream file;                 ///< Input file stream
        std::vector<std::string> headers_;  ///< Column names

        using traits = std::char_traits<char>;

        enum class RecordStatus { Eof, Blank, Record };

        /// @brief Character source reading straight from the file buffer.
        struct StreamSource {
            std::streambuf* buf;
            traits::int_type get() { return buf->sbumpc(); }
            traits::int_type peek() { return buf->sgetc(); }
        };

        /// @brief Character source over an in-memory string.
        struct StringSource {
            std::string_view text;
            std::size_t pos = 0;
            traits::int_type get() {
                return pos < text.size() ? traits::to_int_type(text[pos++])
                                         : traits::eof();
            }
            traits::int_type peek() const {
                return pos < text.size() ? traits::to_int_type(text[pos])
                                         : traits::eof();
            }
        };

        /**
         * @brief Parse one record from a character source.
         * Outside quotes, the delimiter ends a field and (when
         * stop_at_newline) \n, \r\n or \r ends the record. Inside quotes
         * every character is kept, and "" is an escaped quote.
         * @return Eof if the source was already exhausted, Blank for a line
         * with no characters, Record otherwise.
         */
        template <typename Source>
        static RecordStatus parse_record(Source& src,
                                         std::vector<std::string>& out,
                                         const bool stop_at_newline) {
            out.clear();
            std::string field;
            bool in_quotes = false;
            bool has_content = false;

            for (auto ch = src.get(); !traits::eq_int_type(ch, traits::eof());
                 ch = src.get()) {
                const char c = traits::to_char_type(ch);

                if (!in_quotes && stop_at_newline && (c == '\n' || c == '\r')) {
                    if (c == '\r' && traits::eq_int_type(
                                         src.peek(), traits::to_int_type('\n')))
                        src.get();
                    if (!has_content) return RecordStatus::Blank;
                    out.push_back(std::move(field));
                    return RecordStatus::Record;
                }

                has_content = true;

                if (c == '"') {
                    if (in_quotes &&
                        traits::eq_int_type(src.peek(),
                                            traits::to_int_type('"'))) {
                        src.get();
                        field.push_back('"');
                    } else {
                        in_quotes = !in_quotes;
                    }
                } else if (c == Delim && !in_quotes) {
                    out.push_back(std::move(field));
                    field.clear();
                } else {
                    field.push_back(c);
                }
            }

            if (!has_content) return RecordStatus::Eof;
            out.push_back(std::move(field));
            return RecordStatus::Record;
        }

        /**
         * @brief Read the next non-blank record from the file.
         * @return false at end of file.
         */
        bool read_record(std::vector<std::string>& out) {
            StreamSource src{file.rdbuf()};
            for (;;) {
                switch (parse_record(src, out, true)) {
                    case RecordStatus::Record:
                        return true;
                    case RecordStatus::Eof:
                        return false;
                    case RecordStatus::Blank:
                        break;
                }
            }
        }

        /// @brief Skip a UTF-8 byte order mark at the start of the file.
        void skip_bom() {
            constexpr std::array<char, 3> bom{'\xEF', '\xBB', '\xBF'};
            std::array<char, 3> head{};
            auto* buf = file.rdbuf();
            if (buf->sgetn(head.data(), 3) != 3 || head != bom)
                buf->pubseekpos(0, std::ios::in);
        }

        /**
         * @brief Read the header row into headers_.
         * Only called if Header = true.
         */
        void read_header() { read_record(headers_); }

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
