#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace CSVReader::detail {

    /**
     * @brief Splits CSV text that is already in memory into records and
     * fields, without copying unquoted fields.
     *
     * The rules are the same as CSVParser::read_row():
     * - outside quotes, Delim ends a field and \n, \r\n or \r ends a record;
     * - a quote opens or closes a quoted section anywhere in a field, and ""
     *   inside quotes is a literal quote;
     * - a line with no characters at all is skipped;
     * - an unterminated quote runs to the end of the text.
     *
     * Fields without quotes are views into the text. Fields with quotes are
     * unescaped into an internal buffer, so a field view is only valid until
     * the callback for the next field returns.
     *
     * @tparam Delim Field delimiter.
     */
    template <char Delim>
    class Tokenizer {
    public:
        explicit Tokenizer(const std::string_view text) noexcept
            : text_(text) {}

        /**
         * @brief Read the next non-blank record.
         * Calls on_field(index, field) for each field, in order.
         * @return The number of fields, or 0 at the end of the text.
         */
        template <typename OnField>
        std::size_t next_record(OnField&& on_field) {
            if (!skip_blank_lines()) return 0;
            std::size_t index = 0;
            for (;;) {
                on_field(index++, next_field());
                if (pos_ >= text_.size()) return index;
                const char c = text_[pos_++];
                if (c == Delim) continue;
                if (c == '\r' && pos_ < text_.size() && text_[pos_] == '\n')
                    ++pos_;
                return index;
            }
        }

        /// @brief Start again from the beginning of the text.
        void rewind() noexcept { pos_ = 0; }

    private:
        std::string_view text_;
        std::size_t pos_ = 0;
        std::string scratch_;

        [[nodiscard]] static constexpr bool is_special(const char c) noexcept {
            return c == Delim || c == '"' || c == '\n' || c == '\r';
        }

        bool skip_blank_lines() noexcept {
            while (pos_ < text_.size()) {
                const char c = text_[pos_];
                if (c == '\n') {
                    ++pos_;
                } else if (c == '\r') {
                    ++pos_;
                    if (pos_ < text_.size() && text_[pos_] == '\n') ++pos_;
                } else {
                    return true;
                }
            }
            return false;
        }

        /// @brief Read one field; pos_ ends on its delimiter or line break.
        std::string_view next_field() {
            const std::size_t start = pos_;
            while (pos_ < text_.size() && !is_special(text_[pos_])) ++pos_;
            if (pos_ >= text_.size() || text_[pos_] != '"')
                return text_.substr(start, pos_ - start);

            scratch_.assign(text_.data() + start, pos_ - start);
            static constexpr char unquoted_stops[] = {Delim, '"', '\n', '\r'};
            bool in_quotes = false;
            while (pos_ < text_.size()) {
                if (in_quotes) {
                    const auto quote = text_.find('"', pos_);
                    if (quote == std::string_view::npos) {
                        scratch_.append(text_.substr(pos_));
                        pos_ = text_.size();
                        break;
                    }
                    scratch_.append(text_.substr(pos_, quote - pos_));
                    if (quote + 1 < text_.size() && text_[quote + 1] == '"') {
                        scratch_.push_back('"');
                        pos_ = quote + 2;
                    } else {
                        in_quotes = false;
                        pos_ = quote + 1;
                    }
                    continue;
                }
                const auto stop = text_.find_first_of(
                    std::string_view(unquoted_stops, sizeof unquoted_stops),
                    pos_);
                const auto end =
                    stop == std::string_view::npos ? text_.size() : stop;
                scratch_.append(text_.substr(pos_, end - pos_));
                pos_ = end;
                if (pos_ >= text_.size() || text_[pos_] != '"') break;
                in_quotes = true;
                ++pos_;
            }
            return scratch_;
        }
    };

}  // namespace CSVReader::detail
