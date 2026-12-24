#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "csvreader/dataframe.hpp"
#include "csvreader/parser.hpp"
#include "csvreader/utils.hpp"

namespace reference {

    using namespace CSVReader;
    using namespace CSVReader::detail;

    using RawCell = std::optional<std::string>;
    [[nodiscard]] inline bool cell_is_null(
        const RawCell& cell,
        const std::span<const std::string_view> null_tokens) {
        return !cell || is_null_token(*cell, null_tokens);
    }

    [[nodiscard]] inline DType infer_cells(
        const std::vector<RawCell>& cells,
        const std::span<const std::string_view> null_tokens,
        const std::size_t limit) {
        const auto scan = [&](const std::size_t n) {
            auto result = DType::Null;
            for (std::size_t i = 0; i < n && result != DType::String; ++i) {
                if (cell_is_null(cells[i], null_tokens)) continue;
                result = promote(result, detect_type(*cells[i]));
            }
            return result;
        };
        auto result =
            scan(limit == 0 ? cells.size() : std::min(limit, cells.size()));
        if (result == DType::Null) result = scan(cells.size());
        return result == DType::Null ? DType::String : result;
    }

    template <ColumnType T>
    [[nodiscard]] std::optional<T> parse_cell(const std::string& text) {
        if constexpr (std::same_as<T, std::string>)
            return text;
        else if constexpr (std::same_as<T, bool>)
            return parse_bool(text);
        else if constexpr (std::same_as<T, std::int64_t>)
            return parse_int64(text);
        else
            return parse_double(text);
    }

    template <ColumnType T>
    [[nodiscard]] std::expected<AnyColumn, std::size_t> build_typed(
        const std::string& name, const std::vector<RawCell>& cells,
        const std::span<const std::string_view> null_tokens) {
        Column<T> col(name);
        for (std::size_t i = 0; i < cells.size(); ++i) {
            if (cell_is_null(cells[i], null_tokens)) {
                col.push_null();
                continue;
            }
            auto v = parse_cell<T>(*cells[i]);
            if (!v) return std::unexpected(i);
            col.push_back(std::move(*v));
        }
        return AnyColumn(std::move(col));
    }

    [[nodiscard]] inline std::expected<AnyColumn, std::size_t> build_column(
        const std::string& name, const std::vector<RawCell>& cells,
        const DType type, const std::span<const std::string_view> null_tokens) {
        switch (type) {
            case DType::Bool:
                return build_typed<bool>(name, cells, null_tokens);
            case DType::Int64:
                return build_typed<std::int64_t>(name, cells, null_tokens);
            case DType::Double:
                return build_typed<double>(name, cells, null_tokens);
            case DType::Null:
            case DType::String:
                break;
        }
        return build_typed<std::string>(name, cells, null_tokens);
    }

    [[nodiscard]] inline std::vector<std::string> unique_names(
        std::vector<std::string> names) {
        std::unordered_set<std::string> used;
        for (std::size_t i = 0; i < names.size(); ++i) {
            if (names[i].empty()) names[i] = std::format("Unnamed: {}", i);
            if (used.contains(names[i])) {
                const auto base = names[i];
                for (std::size_t k = 1;; ++k) {
                    auto candidate = std::format("{}.{}", base, k);
                    if (!used.contains(candidate)) {
                        names[i] = std::move(candidate);
                        break;
                    }
                }
            }
            used.insert(names[i]);
        }
        return names;
    }

    template <char Delim, bool Header>
    [[nodiscard]] std::expected<DataFrame, Error> read_impl(
        const std::string_view path, const ReadOptions& options) {
        std::optional<CSVParser<Delim, Header>> parser;
        try {
            parser.emplace(path);
        } catch (const std::runtime_error&) {
            return std::unexpected(
                Error{Error::Kind::FileNotFound,
                      std::format("cannot open '{}'", path)});
        }

        std::vector<std::string> names;
        std::optional<CSVRow> first;
        if constexpr (Header) {
            names = parser->headers();
        } else {
            first = parser->read_row();
            if (first)
                for (std::size_t i = 0; i < first->size(); ++i)
                    names.push_back(std::to_string(i));
        }
        if (names.empty())
            return std::unexpected(Error{Error::Kind::EmptyFile,
                                         std::format("'{}' is empty", path)});
        names = unique_names(std::move(names));

        const auto ncols = names.size();
        std::vector<std::vector<RawCell>> cells(ncols);
        std::size_t row = 0;

        const auto add_row = [&](const CSVRow& r) -> std::optional<Error> {
            const auto& f = r.raw_fields();
            if (f.size() > ncols ||
                (f.size() < ncols && options.ragged == RaggedRows::Error))
                return Error{Error::Kind::RaggedRow,
                             std::format("row {} has {} fields, expected {}",
                                         row, f.size(), ncols),
                             row};
            for (std::size_t c = 0; c < ncols; ++c) {
                if (c < f.size())
                    cells[c].emplace_back(std::string(f[c]));
                else
                    cells[c].emplace_back(std::nullopt);
            }
            ++row;
            return std::nullopt;
        };

        if (first)
            if (auto e = add_row(*first)) return std::unexpected(*e);
        while (auto r = parser->read_row())
            if (auto e = add_row(*r)) return std::unexpected(*e);

        for (const auto& [name, type] : options.dtypes) {
            if (std::ranges::find(names, name) == names.end())
                return std::unexpected(
                    Error{Error::Kind::UnknownColumn,
                          std::format("dtype override for unknown column '{}'",
                                      name)});
            if (type == DType::Null)
                return std::unexpected(Error{
                    Error::Kind::InvalidArgument,
                    std::format("column '{}' cannot be forced to Null", name)});
        }

        const std::vector<std::string_view> tokens(options.null_tokens.begin(),
                                                   options.null_tokens.end());

        std::vector<AnyColumn> columns;
        columns.reserve(ncols);
        for (std::size_t c = 0; c < ncols; ++c) {
            const auto forced = options.dtypes.find(names[c]);
            if (forced != options.dtypes.end()) {
                auto built =
                    build_column(names[c], cells[c], forced->second, tokens);
                if (!built)
                    return std::unexpected(Error{
                        Error::Kind::TypeMismatch,
                        std::format("column '{}', row {}: '{}' does not fit "
                                    "the requested type",
                                    names[c], built.error(),
                                    *cells[c][built.error()]),
                        built.error()});
                columns.push_back(std::move(*built));
                continue;
            }

            auto type = infer_cells(cells[c], tokens, options.infer_rows);
            auto built = build_column(names[c], cells[c], type, tokens);
            if (!built) {
                type = infer_cells(cells[c], tokens, 0);
                built = build_column(names[c], cells[c], type, tokens);
            }
            columns.push_back(std::move(*built));
        }

        return DataFrame(std::move(columns));
    }

    template <char Delim>
    [[nodiscard]] std::expected<DataFrame, Error> read_with(
        const std::string_view path, const ReadOptions& options) {
        return options.has_header ? read_impl<Delim, true>(path, options)
                                  : read_impl<Delim, false>(path, options);
    }

    [[nodiscard]] inline std::expected<DataFrame, Error> read(
        const std::string_view path, const ReadOptions& options = {}) {
        switch (options.delimiter) {
            case ',':
                return read_with<','>(path, options);
            case ';':
                return read_with<';'>(path, options);
            case '\t':
                return read_with<'\t'>(path, options);
            case '|':
                return read_with<'|'>(path, options);
            default:
                return std::unexpected(
                    Error{Error::Kind::UnsupportedDelimiter,
                          std::format("unsupported delimiter '{}'",
                                      options.delimiter)});
        }
    }

}
