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

    EXPECT_EQ(std::get<0>(*row), 13300000);
    EXPECT_EQ(std::get<1>(*row), 7420);
    EXPECT_EQ(std::get<4>(*row), 3);
    EXPECT_EQ(std::get<5>(*row), "yes");
    EXPECT_EQ(std::get<12>(*row), "furnished");
}

TEST(ParserTest, ParseThreeRowsCorrectly) {
    CSVReader::CSVParser<','> parser(dataFile("housing.csv"));

    auto r1 = parser.parse_row<int, int, int, int, int, std::string,
                               std::string, std::string, std::string,
                               std::string, int, std::string, std::string>();

    auto r2 = parser.parse_row<int, int, int, int, int, std::string,
                               std::string, std::string, std::string,
                               std::string, int, std::string, std::string>();

    auto r3 = parser.parse_row<int, int, int, int, int, std::string,
                               std::string, std::string, std::string,
                               std::string, int, std::string, std::string>();

    ASSERT_TRUE(r1.has_value());
    ASSERT_TRUE(r2.has_value());
    ASSERT_TRUE(r3.has_value());

    EXPECT_EQ(std::get<0>(*r1), 13300000);
    EXPECT_EQ(std::get<0>(*r2), 12250000);
    EXPECT_EQ(std::get<0>(*r3), 12250000);
    EXPECT_EQ(std::get<12>(*r3), "semi-furnished");
}

TEST(ParserTest, ThrowsAtEOF) {
    CSVReader::CSVParser<','> parser(dataFile("test_basic.csv"));

    auto x = parser.parse_row<int, double, std::string>();
    auto y = parser.parse_row<int, double, std::string>();
    auto z = parser.parse_row<int, double, std::string>();

    auto eof = parser.parse_row<int, double, std::string>();
    ASSERT_FALSE(eof.has_value());
}

TEST(ParserTest, HeaderIsTreatedAsData) {
    CSVReader::CSVParser<',', false> parser(dataFile("housing.csv"));

    auto headerRow =
        parser.parse_row<std::string, std::string, std::string, std::string,
                         std::string, std::string, std::string, std::string,
                         std::string, std::string, std::string, std::string,
                         std::string>();

    EXPECT_EQ(std::get<0>(*headerRow), "price");
    EXPECT_EQ(std::get<12>(*headerRow), "furnishingstatus");
}

TEST(ParserTest, WrongColumnCountThrows) {
    CSVReader::CSVParser<','> parser(dataFile("housing.csv"));

    const auto res = parser.parse_row<int, int>();
    ASSERT_FALSE(res.has_value());
}

TEST(ParserTest, BadIntegerThrows) {
    CSVReader::CSVParser<','> parser(dataFile("test_malformed.csv"));

    const auto res = parser.parse_row<int, int, int>();
    ASSERT_FALSE(res.has_value());
}

TEST(ParserTest, QuotedCommaField) {
    std::string s = R"(1,"hello, world",2)";

    const auto fields = CSVReader::CSVParser<','>::split_line(s);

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
    const auto fields = CSVReader::CSVParser<','>::split_line("1,,3");

    ASSERT_EQ(fields.size(), 3);
    EXPECT_EQ(fields[1], "");
}

TEST(ParserTest, MissingFieldThrowsOnTypedParse) {
    CSVReader::CSVParser<','> parser(dataFile("test_mixed.csv"));

    const auto res = parser.parse_row<int, int, int, int>();
    ASSERT_FALSE(res.has_value());
}

TEST(ParserTest, ParseAllHousingRows) {
    CSVReader::CSVParser<','> parser(dataFile("housing.csv"));

    int count = 0;

    while (true) {
        auto row =
            parser.parse_row<int, int, int, int, int, std::string, std::string,
                             std::string, std::string, std::string, int,
                             std::string, std::string>();
        if (!row.has_value()) break;
        count++;
    }

    EXPECT_GT(count, 100);
}