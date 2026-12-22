#pragma once

#include <DataFrame/DataFrame.h>
#include <fast-cpp-csv-parser/csv.h>
#include <rapidcsv.h>

#include <charconv>
#include <cmath>
#include <cstddef>
#include <csv.hpp>
#include <csvreader/csvreader.hpp>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace bench {

    struct Library {
        std::string_view name;
        double (*read_mean_price)(const std::string& path);
    };

    inline double mean_of(double sum, std::size_t count) {
        if (count == 0) throw std::runtime_error("no prices read");
        return sum / static_cast<double>(count);
    }

    inline double csvreader_mean(const std::string& path) {
        auto df = CSVReader::read(path);
        if (!df) throw std::runtime_error(df.error().message);
        const auto* price = df->get<double>("price");
        if (price == nullptr)
            throw std::runtime_error("price is not a double column");
        return price->mean().value();
    }

    inline double rapidcsv_mean(const std::string& path) {
        const rapidcsv::Document doc(
            path, rapidcsv::LabelParams(0, -1), rapidcsv::SeparatorParams(),
            rapidcsv::ConverterParams(
                true, std::numeric_limits<double>::quiet_NaN(), 0));
        double sum = 0.0;
        std::size_t count = 0;
        for (const double v : doc.GetColumn<double>("price")) {
            if (std::isnan(v)) continue;
            sum += v;
            ++count;
        }
        return mean_of(sum, count);
    }

    inline double csv_parser_mean(const std::string& path) {
        csv::CSVReader reader(path);
        double sum = 0.0;
        std::size_t count = 0;
        for (csv::CSVRow& row : reader) {
            csv::CSVField price = row["price"];
            if (price.is_null()) continue;
            sum += price.get<double>();
            ++count;
        }
        return mean_of(sum, count);
    }

    inline double fast_cpp_mean(const std::string& path) {
        io::CSVReader<7, io::trim_chars<>, io::double_quote_escape<',', '"'>>
            in(path);
        in.read_header(io::ignore_no_column, "id", "symbol", "price", "qty",
                       "side", "venue", "note");
        long long id = 0;
        long long qty = 0;
        std::string symbol;
        std::string side;
        std::string venue;
        std::string note;
        char* price = nullptr;
        double sum = 0.0;
        std::size_t count = 0;
        while (in.read_row(id, symbol, price, qty, side, venue, note)) {
            const std::string_view text(price);
            if (text.empty()) continue;
            double v = 0.0;
            std::from_chars(text.data(), text.data() + text.size(), v);
            sum += v;
            ++count;
        }
        return mean_of(sum, count);
    }

    inline double dataframe_mean(const std::string& path) {
        using hmdf::file_dtypes;
        hmdf::StdDataFrame<unsigned long> df;
        hmdf::ReadParams params;
        params.skip_first_line = true;
        params.schema = {
            {hmdf::DF_INDEX_COL_NAME, file_dtypes::ULONG, 0, 0},
            {"symbol", file_dtypes::STRING, 0, 1},
            {"price", file_dtypes::DOUBLE, 0, 2},
            {"qty", file_dtypes::LONG, 0, 3},
            {"side", file_dtypes::STRING, 0, 4},
            {"venue", file_dtypes::STRING, 0, 5},
            {"note", file_dtypes::STRING, 0, 6},
        };
        df.read(path.c_str(), hmdf::io_format::csv2, params);
        double sum = 0.0;
        std::size_t count = 0;
        for (const double v : df.get_column<double>("price")) {
            if (std::isnan(v)) continue;
            sum += v;
            ++count;
        }
        return mean_of(sum, count);
    }

    inline const std::vector<Library>& libraries() {
        static const std::vector<Library> all{
            {"csvreader", &csvreader_mean},
            {"rapidcsv", &rapidcsv_mean},
            {"csv-parser", &csv_parser_mean},
            {"fast-cpp-csv-parser", &fast_cpp_mean},
            {"hosseinmoein-dataframe", &dataframe_mean},
        };
        return all;
    }

}  // namespace bench
