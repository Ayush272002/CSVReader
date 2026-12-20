#pragma once

#include <gtest/gtest.h>

#include <cctype>
#include <filesystem>
#include <format>
#include <fstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

#include "csvreader/dataframe.hpp"

inline std::string dataFile(const std::string_view f) {
    return std::string(TEST_DATA_DIR) + "/" + std::string(f);
}

class TempCsv {
public:
    explicit TempCsv(const std::string_view content) {
        static int counter = 0;
        const auto* info =
            ::testing::UnitTest::GetInstance()->current_test_info();
        auto stem = std::format("csvreader_{}_{}_{}", info->test_suite_name(),
                                info->name(), counter++);
        for (auto& c : stem)
            if (!std::isalnum(static_cast<unsigned char>(c))) c = '_';
        path_ = std::filesystem::temp_directory_path() / (stem + ".csv");
        std::ofstream out(path_, std::ios::binary);
        out << content;
    }

    TempCsv(const TempCsv&) = delete;
    TempCsv& operator=(const TempCsv&) = delete;

    ~TempCsv() {
        std::error_code ec;
        std::filesystem::remove(path_, ec);
    }

    [[nodiscard]] std::string path() const { return path_.string(); }

private:
    std::filesystem::path path_;
};

template <CSVReader::ColumnType T>
const CSVReader::Column<T>& column_of(const CSVReader::DataFrame& df,
                                      const std::string_view name) {
    const auto* c = df.get<T>(name);
    if (c == nullptr)
        throw std::runtime_error(
            std::format("no column '{}' of the requested type", name));
    return *c;
}

template <CSVReader::ColumnType T>
const CSVReader::Column<T>& column_of(CSVReader::DataFrame&&,
                                      std::string_view) = delete;
