#include <gtest/gtest.h>

#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "csvreader/parser.hpp"

static std::string dataFile(const std::string_view f) {
    return std::string(TEST_DATA_DIR) + "/" + f.data();
}

TEST(ParserTest, CanOpenAndReadHeader) {
    const CSVReader::CSVParser parser(dataFile("housing.csv"));

    const auto& h = parser.headers();
    ASSERT_EQ(h.size(), 13);
    EXPECT_EQ(h[0], "price");
    EXPECT_EQ(h[5], "mainroad");
    EXPECT_EQ(h[12], "furnishingstatus");
}

TEST(ParserTest, ParseFirstHousingRow) {
    CSVReader::CSVParser<','> parser(dataFile("housing.csv"));

    auto row = parser.parse_row<int, int, int, int, int, std::string,
                                std::string, std::string, std::string,
                                std::string, int, std::string, std::string>();

    EXPECT_EQ(std::get<0>(row), 13300000);
    EXPECT_EQ(std::get<1>(row), 7420);
    EXPECT_EQ(std::get<4>(row), 3);
    EXPECT_EQ(std::get<5>(row), "yes");
    EXPECT_EQ(std::get<12>(row), "furnished");
}

TEST(ParserTest, ParseThreeRowsCorrectly) {
    CSVReader::CSVParser<','> parser(dataFile("housing.csv"));

    using Row = std::tuple<int, int, int, int, int, std::string, std::string,
                           std::string, std::string, std::string, int,
                           std::string, std::string>;

    Row r1 = parser.parse_row<int, int, int, int, int, std::string, std::string,
                              std::string, std::string, std::string, int,
                              std::string, std::string>();

    Row r2 = parser.parse_row<int, int, int, int, int, std::string, std::string,
                              std::string, std::string, std::string, int,
                              std::string, std::string>();

    Row r3 = parser.parse_row<int, int, int, int, int, std::string, std::string,
                              std::string, std::string, std::string, int,
                              std::string, std::string>();

    EXPECT_EQ(std::get<0>(r1), 13300000);
    EXPECT_EQ(std::get<0>(r2), 12250000);
    EXPECT_EQ(std::get<0>(r3), 12250000);
    EXPECT_EQ(std::get<12>(r3), "semi-furnished");
}

TEST(ParserTest, ThrowsAtEOF) {
    CSVReader::CSVParser<','> parser(dataFile("test_basic.csv"));

    parser.parse_row<int, double, std::string>();
    parser.parse_row<int, double, std::string>();
    parser.parse_row<int, double, std::string>();

    EXPECT_THROW((parser.parse_row<int, double, std::string>()),
                 std::runtime_error);
}

TEST(ParserTest, HeaderIsTreatedAsData) {
    CSVReader::CSVParser<',', false> parser(dataFile("housing.csv"));

    auto headerRow =
        parser.parse_row<std::string, std::string, std::string, std::string,
                         std::string, std::string, std::string, std::string,
                         std::string, std::string, std::string, std::string,
                         std::string>();

    EXPECT_EQ(std::get<0>(headerRow), "price");
    EXPECT_EQ(std::get<12>(headerRow), "furnishingstatus");
}

TEST(ParserTest, WrongColumnCountThrows) {
    CSVReader::CSVParser<','> parser(dataFile("housing.csv"));

    EXPECT_THROW((parser.parse_row<int, int>()), std::runtime_error);
}

TEST(ParserTest, BadIntegerThrows) {
    CSVReader::CSVParser<','> parser(dataFile("test_malformed.csv"));

    EXPECT_THROW((parser.parse_row<int, int, int>()), std::runtime_error);
}

TEST(ParserTest, QuotedCommaField) {
    std::string s = R"(1,"hello, world",2)";

    auto fields = CSVReader::CSVParser<','>::split_line(s);

    ASSERT_EQ(fields.size(), 3);
    EXPECT_EQ(fields[1], "hello, world");
}

TEST(ParserTest, EmbeddedDoubleQuotes) {
    const std::string s = R"(1,"He said ""Hi""",3)";

    const auto fields = CSVReader::CSVParser<','>::split_line(s);

    ASSERT_EQ(fields.size(), 3);
    EXPECT_EQ(fields[1], R"(He said "Hi")");
}

TEST(ParserTest, EmptyFieldIsEmptyString) {
    auto fields = CSVReader::CSVParser<','>::split_line("1,,3");

    ASSERT_EQ(fields.size(), 3);
    EXPECT_EQ(fields[1], "");
}

TEST(ParserTest, MissingFieldThrowsOnTypedParse) {
    CSVReader::CSVParser<','> parser(dataFile("test_mixed.csv"));

    EXPECT_THROW((parser.parse_row<int, int, int, int>()), std::runtime_error);
}

TEST(ParserTest, ParseAllHousingRows) {
    CSVReader::CSVParser<','> parser(dataFile("housing.csv"));

    int count = 0;

    try {
        while (true) {
            parser.parse_row<int, int, int, int, int, std::string, std::string,
                             std::string, std::string, std::string, int,
                             std::string, std::string>();
            count++;
        }
    } catch (...) {
    }

    EXPECT_GT(count, 100);
}