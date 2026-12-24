#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "TestHelpers.hpp"
#include "csvreader/parser.hpp"
#include "csvreader/tokenizer.hpp"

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

using CSVReader::CSVParser;
using CSVReader::parse_field;

static std::vector<std::string> fields_of(const CSVReader::CSVRow& row) {
    return {row.raw_fields().begin(), row.raw_fields().end()};
}

using Fields = std::vector<std::string>;

TEST(ParseFieldTest, ValidValues) {
    EXPECT_EQ(parse_field<int>("-42"), -42);
    EXPECT_EQ(parse_field<double>("1e3"), 1000.0);
    EXPECT_EQ(parse_field<std::int64_t>("9223372036854775807"), INT64_MAX);
    EXPECT_EQ(parse_field<std::string>("hello"), "hello");
}

TEST(ParseFieldTest, RejectsTrailingCharacters) {
    EXPECT_FALSE(parse_field<int>("88.0").has_value());
    EXPECT_FALSE(parse_field<int>("12abc").has_value());
    EXPECT_FALSE(parse_field<double>("1.5abc").has_value());
    EXPECT_FALSE(parse_field<double>("1.5.2").has_value());
    EXPECT_FALSE(parse_field<int>("5 ").has_value());
}

TEST(ParseFieldTest, RejectsLeadingWhitespace) {
    EXPECT_FALSE(parse_field<int>(" 5").has_value());
}

TEST(ParseFieldTest, EmptyField) {
    EXPECT_FALSE(parse_field<int>("").has_value());
    EXPECT_FALSE(parse_field<double>("").has_value());
    EXPECT_EQ(parse_field<std::string>(""), "");
}

TEST(ParseFieldTest, Overflow) {
    EXPECT_FALSE(parse_field<int>("99999999999").has_value());
    EXPECT_FALSE(parse_field<std::int8_t>("200").has_value());
    EXPECT_FALSE(parse_field<unsigned>("-1").has_value());
}

TEST(ParseFieldTest, StringKeepsWhitespace) {
    EXPECT_EQ(parse_field<std::string>("  padded  "), "  padded  ");
}

TEST(SplitLineTest, TrailingDelimiter) {
    EXPECT_EQ(CSVParser<','>::split_line("a,b,"), (Fields{"a", "b", ""}));
}

TEST(SplitLineTest, LeadingDelimiter) {
    EXPECT_EQ(CSVParser<','>::split_line(",a"), (Fields{"", "a"}));
}

TEST(SplitLineTest, OnlyDelimiters) {
    EXPECT_EQ(CSVParser<','>::split_line(",,"), (Fields{"", "", ""}));
}

TEST(SplitLineTest, EmptyLineIsOneEmptyField) {
    EXPECT_EQ(CSVParser<','>::split_line(""), (Fields{""}));
}

TEST(SplitLineTest, QuotedEmptyFields) {
    EXPECT_EQ(CSVParser<','>::split_line(R"("")"), (Fields{""}));
    EXPECT_EQ(CSVParser<','>::split_line(R"("","")"), (Fields{"", ""}));
}

TEST(SplitLineTest, FieldThatIsOnlyAnEscapedQuote) {
    EXPECT_EQ(CSVParser<','>::split_line(R"("""")"), (Fields{"\""}));
}

TEST(SplitLineTest, WhitespaceAroundFieldsIsKept) {
    EXPECT_EQ(CSVParser<','>::split_line(" a , b "), (Fields{" a ", " b "}));
}

TEST(SplitLineTest, SemicolonDelimiter) {
    EXPECT_EQ(CSVParser<';'>::split_line("a;b,c;d"), (Fields{"a", "b,c", "d"}));
}

TEST(SplitLineTest, TabDelimiter) {
    EXPECT_EQ(CSVParser<'\t'>::split_line("a\tb c\t"),
              (Fields{"a", "b c", ""}));
}

TEST(SplitLineTest, QuotedCustomDelimiter) {
    EXPECT_EQ(CSVParser<';'>::split_line(R"(1;"x;y";2)"),
              (Fields{"1", "x;y", "2"}));
}

TEST(SplitLineTest, UnicodeFieldsPreserved) {
    EXPECT_EQ(CSVParser<','>::split_line("caf\xC3\xA9,\xE4\xB8\x96"),
              (Fields{"caf\xC3\xA9", "\xE4\xB8\x96"}));
}

TEST(SplitLineTest, LongField) {
    const std::string big(100'000, 'x');
    const auto f = CSVParser<','>::split_line(big + ",y");
    ASSERT_EQ(f.size(), 2u);
    EXPECT_EQ(f[0].size(), 100'000u);
}

TEST(ParserFileTest, MissingFileThrows) {
    EXPECT_THROW(CSVParser<','>("/definitely/not/a/real/file.csv"),
                 std::runtime_error);
}

TEST(ParserFileTest, FileNameFromNonTerminatedStringView) {
    const TempCsv f("a,b\n1,2\n");
    const std::string padded = f.path() + "XYZ";
    const std::string_view name =
        std::string_view(padded).substr(0, f.path().size());
    CSVParser<','> parser(name);
    EXPECT_EQ(parser.headers(), (Fields{"a", "b"}));
}

TEST(ParserFileTest, EmptyFile) {
    const TempCsv f("");
    CSVParser<','> parser(f.path());
    EXPECT_TRUE(parser.headers().empty());
    EXPECT_FALSE(parser.read_row().has_value());
}

TEST(ParserFileTest, EmptyFileWithoutHeader) {
    const TempCsv f("");
    CSVParser<',', false> parser(f.path());
    EXPECT_FALSE(parser.read_row().has_value());
}

TEST(ParserFileTest, HeaderOnly) {
    const TempCsv f("a,b\n");
    CSVParser<','> parser(f.path());
    EXPECT_EQ(parser.headers(), (Fields{"a", "b"}));
    EXPECT_FALSE(parser.read_row().has_value());
}

TEST(ParserFileTest, HeaderOnlyNoTrailingNewline) {
    const TempCsv f("a,b");
    CSVParser<','> parser(f.path());
    EXPECT_EQ(parser.headers(), (Fields{"a", "b"}));
    EXPECT_FALSE(parser.read_row().has_value());
}

TEST(ParserFileTest, TrailingNewlineDoesNotAddRow) {
    const TempCsv f("a,b\n1,2\n");
    CSVParser<','> parser(f.path());
    ASSERT_TRUE(parser.read_row().has_value());
    EXPECT_FALSE(parser.read_row().has_value());
}

TEST(ParserFileTest, NoTrailingNewlineKeepsLastRow) {
    const TempCsv f("a,b\n1,2\n3,4");
    CSVParser<','> parser(f.path());
    ASSERT_TRUE(parser.read_row().has_value());
    const auto last = parser.read_row();
    ASSERT_TRUE(last.has_value());
    EXPECT_EQ(fields_of(*last), (Fields{"3", "4"}));
    EXPECT_FALSE(parser.read_row().has_value());
}

TEST(ParserFileTest, QuotedHeaderNames) {
    const TempCsv f("\"first, name\",age\n");
    CSVParser<','> parser(f.path());
    EXPECT_EQ(parser.headers(), (Fields{"first, name", "age"}));
}

TEST(ParserFileTest, RaggedRowsAreReturnedAsIs) {
    const TempCsv f("a,b,c\n1,2\n1,2,3,4\n");
    CSVParser<','> parser(f.path());
    EXPECT_EQ(parser.read_row()->size(), 2u);
    EXPECT_EQ(parser.read_row()->size(), 4u);
}

TEST(ParserFileTest, ParseRowOnShortRowFailsWithCounts) {
    const TempCsv f("a,b,c\n1,2\n");
    CSVParser<','> parser(f.path());
    const auto r = parser.parse_row<int, int, int>();
    ASSERT_FALSE(r.has_value());
    EXPECT_NE(r.error().find("2"), std::string::npos);
    EXPECT_NE(r.error().find("3"), std::string::npos);
}

TEST(ParserFileTest, ParseRowRejectsPartiallyNumericField) {
    const TempCsv f("a,b\n1,88.0\n");
    CSVParser<','> parser(f.path());
    EXPECT_FALSE((parser.parse_row<int, int>().has_value()));
}

TEST(ParserFileTest, ReadRowAndParseRowShareThePosition) {
    const TempCsv f("a,b\n1,2\n3,4\n5,6\n");
    CSVParser<','> parser(f.path());
    EXPECT_EQ(fields_of(*parser.read_row()), (Fields{"1", "2"}));
    EXPECT_EQ((parser.parse_row<int, int>()), (std::tuple{3, 4}));
    EXPECT_EQ(fields_of(*parser.read_row()), (Fields{"5", "6"}));
}

TEST(ParserFileTest, CrlfLineEndings) {
    const TempCsv f("id,name\r\n1,Alice\r\n2,Bob\r\n");
    CSVParser<','> parser(f.path());
    EXPECT_EQ(parser.headers(), (Fields{"id", "name"}));
    EXPECT_EQ(fields_of(*parser.read_row()), (Fields{"1", "Alice"}));
    EXPECT_EQ((parser.parse_row<int, std::string>()),
              (std::tuple{2, std::string("Bob")}));
    EXPECT_FALSE(parser.read_row().has_value());
}

TEST(ParserFileTest, CrlfNumericLastColumnParses) {
    const TempCsv f("a,b\r\n1,2\r\n");
    CSVParser<','> parser(f.path());
    EXPECT_EQ((parser.parse_row<int, int>()), (std::tuple{1, 2}));
}

TEST(ParserFileTest, Utf8BomIsStrippedFromHeader) {
    const TempCsv f("\xEF\xBB\xBFid,name\n1,A\n");
    CSVParser<','> parser(f.path());
    EXPECT_EQ(parser.headers(), (Fields{"id", "name"}));
}

TEST(ParserFileTest, Utf8BomIsStrippedWithoutHeader) {
    const TempCsv f(
        "\xEF\xBB\xBF"
        "1,2\n");
    CSVParser<',', false> parser(f.path());
    EXPECT_EQ((parser.parse_row<int, int>()), (std::tuple{1, 2}));
}

TEST(ParserFileTest, BlankLinesAreSkipped) {
    const TempCsv f("a,b\n1,2\n\n3,4\n\n");
    CSVParser<','> parser(f.path());
    EXPECT_EQ(fields_of(*parser.read_row()), (Fields{"1", "2"}));
    EXPECT_EQ(fields_of(*parser.read_row()), (Fields{"3", "4"}));
    EXPECT_FALSE(parser.read_row().has_value());
}

TEST(ParserFileTest, BlankCrlfLinesAreSkipped) {
    const TempCsv f("a,b\r\n\r\n1,2\r\n\r\n");
    CSVParser<','> parser(f.path());
    EXPECT_EQ(fields_of(*parser.read_row()), (Fields{"1", "2"}));
    EXPECT_FALSE(parser.read_row().has_value());
}

TEST(ParserFileTest, RowOfEmptyFieldsIsNotBlank) {
    const TempCsv f("a,b\n,\n");
    CSVParser<','> parser(f.path());
    const auto row = parser.read_row();
    ASSERT_TRUE(row.has_value());
    EXPECT_EQ(fields_of(*row), (Fields{"", ""}));
}

TEST(ParserFileTest, QuotedFieldWithNewline) {
    const TempCsv f("id,text\n1,\"line one\nline two\"\n2,plain\n");
    CSVParser<','> parser(f.path());
    EXPECT_EQ(fields_of(*parser.read_row()),
              (Fields{"1", "line one\nline two"}));
    EXPECT_EQ(fields_of(*parser.read_row()), (Fields{"2", "plain"}));
    EXPECT_FALSE(parser.read_row().has_value());
}

TEST(ParserFileTest, QuotedHeaderWithNewline) {
    const TempCsv f("\"multi\nline\",b\n1,2\n");
    CSVParser<','> parser(f.path());
    EXPECT_EQ(parser.headers(), (Fields{"multi\nline", "b"}));
    EXPECT_EQ(fields_of(*parser.read_row()), (Fields{"1", "2"}));
}

TEST(ParserLineEndingTest, LoneCarriageReturn) {
    const TempCsv f("a,b\r1,2\r3,4");
    CSVParser<','> parser(f.path());
    EXPECT_EQ(parser.headers(), (Fields{"a", "b"}));
    EXPECT_EQ(fields_of(*parser.read_row()), (Fields{"1", "2"}));
    EXPECT_EQ(fields_of(*parser.read_row()), (Fields{"3", "4"}));
    EXPECT_FALSE(parser.read_row().has_value());
}

TEST(ParserLineEndingTest, MixedLineEndingsInOneFile) {
    const TempCsv f("a,b\n1,2\r\n3,4\r5,6\n");
    CSVParser<','> parser(f.path());
    EXPECT_EQ(fields_of(*parser.read_row()), (Fields{"1", "2"}));
    EXPECT_EQ(fields_of(*parser.read_row()), (Fields{"3", "4"}));
    EXPECT_EQ(fields_of(*parser.read_row()), (Fields{"5", "6"}));
    EXPECT_FALSE(parser.read_row().has_value());
}

TEST(ParserLineEndingTest, CrlfInsideQuotesIsKept) {
    const TempCsv f("a,b\r\n\"x\r\ny\",2\r\n");
    CSVParser<','> parser(f.path());
    EXPECT_EQ(fields_of(*parser.read_row()), (Fields{"x\r\ny", "2"}));
    EXPECT_FALSE(parser.read_row().has_value());
}

TEST(ParserLineEndingTest, LoneCrInsideQuotesIsKept) {
    const TempCsv f("a\n\"x\ry\"\n");
    CSVParser<','> parser(f.path());
    EXPECT_EQ(fields_of(*parser.read_row()), (Fields{"x\ry"}));
}

TEST(ParserLineEndingTest, CrlfWithSemicolonDelimiter) {
    const TempCsv f("a;b\r\n1;\"x;y\"\r\n");
    CSVParser<';'> parser(f.path());
    EXPECT_EQ(parser.headers(), (Fields{"a", "b"}));
    EXPECT_EQ(fields_of(*parser.read_row()), (Fields{"1", "x;y"}));
}

TEST(ParserLineEndingTest, TrailingEmptyFieldBeforeCrlf) {
    const TempCsv f("a,b\r\n1,\r\n");
    CSVParser<','> parser(f.path());
    EXPECT_EQ(fields_of(*parser.read_row()), (Fields{"1", ""}));
}

TEST(ParserQuoteTest, MultilineFieldWithEscapedQuotesAndDelimiters) {
    const TempCsv f("id,text\n7,\"He said \"\"hi, there\"\"\nthen left\"\n");
    CSVParser<','> parser(f.path());
    EXPECT_EQ(fields_of(*parser.read_row()),
              (Fields{"7", "He said \"hi, there\"\nthen left"}));
}

TEST(ParserQuoteTest, QuotedFieldMadeOfOnlyNewlines) {
    const TempCsv f("a\n\"\n\n\"\n");
    CSVParser<','> parser(f.path());
    EXPECT_EQ(fields_of(*parser.read_row()), (Fields{"\n\n"}));
    EXPECT_FALSE(parser.read_row().has_value());
}

TEST(ParserQuoteTest, QuotedEmptyFieldIsARow) {
    const TempCsv f("a\n\"\"\n");
    CSVParser<','> parser(f.path());
    const auto row = parser.read_row();
    ASSERT_TRUE(row.has_value());
    EXPECT_EQ(fields_of(*row), (Fields{""}));
}

TEST(ParserQuoteTest, UnterminatedQuoteRunsToEndOfFile) {
    const TempCsv f("a,b\n1,\"abc\ndef\n");
    CSVParser<','> parser(f.path());
    EXPECT_EQ(fields_of(*parser.read_row()), (Fields{"1", "abc\ndef\n"}));
    EXPECT_FALSE(parser.read_row().has_value());
}

TEST(ParserQuoteTest, ParseRowAfterMultilineRow) {
    const TempCsv f("id,text\n1,\"a\nb\"\n2,c\n");
    CSVParser<','> parser(f.path());
    EXPECT_EQ((parser.parse_row<int, std::string>()),
              (std::tuple{1, std::string("a\nb")}));
    EXPECT_EQ((parser.parse_row<int, std::string>()),
              (std::tuple{2, std::string("c")}));
}

TEST(ParserQuoteTest, MultilineFieldWithoutHeader) {
    const TempCsv f("\"a\nb\",1\n");
    CSVParser<',', false> parser(f.path());
    EXPECT_EQ(fields_of(*parser.read_row()), (Fields{"a\nb", "1"}));
}

TEST(ParserBlankLineTest, LeadingBlankLinesBeforeHeader) {
    const TempCsv f("\n\r\n\na,b\n1,2\n");
    CSVParser<','> parser(f.path());
    EXPECT_EQ(parser.headers(), (Fields{"a", "b"}));
    EXPECT_EQ(fields_of(*parser.read_row()), (Fields{"1", "2"}));
}

TEST(ParserBlankLineTest, WhitespaceOnlyLineIsNotBlank) {
    const TempCsv f("a\n \n");
    CSVParser<','> parser(f.path());
    EXPECT_EQ(fields_of(*parser.read_row()), (Fields{" "}));
}

TEST(ParserBlankLineTest, OnlyBlankLines) {
    const TempCsv f("\n\n\r\n");
    CSVParser<','> parser(f.path());
    EXPECT_TRUE(parser.headers().empty());
    EXPECT_FALSE(parser.read_row().has_value());
}

TEST(ParserBlankLineTest, ParseRowSkipsBlankLines) {
    const TempCsv f("a,b\n\n1,2\n");
    CSVParser<','> parser(f.path());
    EXPECT_EQ((parser.parse_row<int, int>()), (std::tuple{1, 2}));
}

TEST(ParserBomTest, BomOnlyFile) {
    const TempCsv f("\xEF\xBB\xBF");
    CSVParser<','> parser(f.path());
    EXPECT_TRUE(parser.headers().empty());
    EXPECT_FALSE(parser.read_row().has_value());
}

TEST(ParserBomTest, FilesShorterThanBom) {
    const TempCsv one("a");
    EXPECT_EQ(CSVParser<','>(one.path()).headers(), (Fields{"a"}));
    const TempCsv two("ab");
    EXPECT_EQ(CSVParser<','>(two.path()).headers(), (Fields{"ab"}));
}

TEST(ParserBomTest, PartialBomIsKept) {
    const TempCsv f(
        "\xEF\xBB"
        "a\n");
    CSVParser<','> parser(f.path());
    EXPECT_EQ(parser.headers(), (Fields{"\xEF\xBB"
                                        "a"}));
}

TEST(ParserBomTest, BomLaterInFileIsKept) {
    const TempCsv f(
        "a\n\xEF\xBB\xBF"
        "x\n");
    CSVParser<','> parser(f.path());
    EXPECT_EQ(fields_of(*parser.read_row()), (Fields{"\xEF\xBB\xBF"
                                                     "x"}));
}

TEST(ParserBomTest, BomBeforeQuotedHeader) {
    const TempCsv f("\xEF\xBB\xBF\"id\",name\n");
    CSVParser<','> parser(f.path());
    EXPECT_EQ(parser.headers(), (Fields{"id", "name"}));
}

TEST(ParserByteTest, HighBytesAreNotEndOfFile) {
    const TempCsv f("a,b\n\xFF\xFE,\xFF\n1,2\n");
    CSVParser<','> parser(f.path());
    EXPECT_EQ(fields_of(*parser.read_row()), (Fields{"\xFF\xFE", "\xFF"}));
    EXPECT_EQ(fields_of(*parser.read_row()), (Fields{"1", "2"}));
}

TEST(ParserByteTest, NulByteInsideField) {
    using namespace std::string_view_literals;
    const TempCsv f("a\nx\0y\n"sv);
    CSVParser<','> parser(f.path());
    const auto row = parser.read_row();
    ASSERT_TRUE(row.has_value());
    EXPECT_EQ((*row)[0], "x\0y"sv);
}

TEST(ParserByteTest, HighByteSplitLine) {
    EXPECT_EQ(CSVParser<','>::split_line("\xFF,\xFF"),
              (Fields{"\xFF", "\xFF"}));
}

TEST(SplitLineTest, NewlinesHaveNoSpecialMeaning) {
    EXPECT_EQ(CSVParser<','>::split_line("a\nb,c\r"), (Fields{"a\nb", "c\r"}));
}

TEST(ParserFileTest, ManyRows) {
    std::string content = "id,value\n";
    for (int i = 0; i < 10'000; ++i)
        content += std::format("{},{}\r\n", i, i * 2);
    const TempCsv f(content);
    CSVParser<','> parser(f.path());
    int rows = 0;
    std::tuple<int, int> last{};
    while (auto r = parser.parse_row<int, int>()) {
        last = *r;
        ++rows;
    }
    EXPECT_EQ(rows, 10'000);
    EXPECT_EQ(last, (std::tuple{9'999, 19'998}));
}

TEST(ParserFileTest, PathWithSpaces) {
    const auto dir = std::filesystem::temp_directory_path() / "csvreader dir";
    std::filesystem::create_directories(dir);
    const auto path = dir / "my file.csv";
    {
        std::ofstream out(path, std::ios::binary);
        out << "a\n1\n";
    }
    CSVParser<','> parser(path.string());
    EXPECT_EQ(parser.headers(), (Fields{"a"}));
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

TEST(ParseFieldTest, DefaultStringViewIsNullAndNeverParses) {
    EXPECT_FALSE(parse_field<int>(std::string_view{}).has_value());
    EXPECT_FALSE(parse_field<double>(std::string_view{}).has_value());
    EXPECT_FALSE(parse_field<std::string>(std::string_view{}).has_value());
    EXPECT_EQ(parse_field<std::string>(std::string_view("")), "");
}

static std::vector<Fields> tokenize_all(const std::string_view text) {
    CSVReader::detail::Tokenizer<','> tokenizer(text);
    std::vector<Fields> records;
    for (;;) {
        Fields fields;
        const auto count = tokenizer.next_record(
            [&fields](std::size_t, const std::string_view f) {
                fields.emplace_back(f);
            });
        if (count == 0) break;
        EXPECT_EQ(count, fields.size());
        records.push_back(std::move(fields));
    }
    return records;
}

static std::vector<Fields> parse_all(const std::string& text) {
    const TempCsv f(text);
    CSVParser<',', false> parser(f.path());
    std::vector<Fields> records;
    while (const auto row = parser.read_row())
        records.push_back(fields_of(*row));
    return records;
}

TEST(TokenizerTest, SimpleRecords) {
    EXPECT_EQ(tokenize_all("a,b\n1,2\n"),
              (std::vector<Fields>{{"a", "b"}, {"1", "2"}}));
}

TEST(TokenizerTest, EmptyAndBlankInput) {
    EXPECT_TRUE(tokenize_all("").empty());
    EXPECT_TRUE(tokenize_all("\n\r\n\r").empty());
}

TEST(TokenizerTest, LineEndingsAndBlankLines) {
    EXPECT_EQ(tokenize_all("a\r\n\r\nb\rc\n\nd"),
              (std::vector<Fields>{{"a"}, {"b"}, {"c"}, {"d"}}));
}

TEST(TokenizerTest, TrailingDelimiterAtEndOfText) {
    EXPECT_EQ(tokenize_all("a,"), (std::vector<Fields>{{"a", ""}}));
    EXPECT_EQ(tokenize_all(","), (std::vector<Fields>{{"", ""}}));
}

TEST(TokenizerTest, QuotedFields) {
    EXPECT_EQ(tokenize_all("\"a,b\",\"c\"\"d\"\n\"\"\n"),
              (std::vector<Fields>{{"a,b", "c\"d"}, {""}}));
}

TEST(TokenizerTest, QuotesInTheMiddleOfAField) {
    EXPECT_EQ(tokenize_all("ab\"c,d\"e,f\n"),
              (std::vector<Fields>{{"abc,de", "f"}}));
}

TEST(TokenizerTest, MultilineAndUnterminatedQuotes) {
    EXPECT_EQ(tokenize_all("\"x\r\ny\",1\n\"open\nrest"),
              (std::vector<Fields>{{"x\r\ny", "1"}, {"open\nrest"}}));
}

TEST(TokenizerTest, UnquotedFieldsAreViewsIntoTheText) {
    const std::string text = "abc,def\n";
    CSVReader::detail::Tokenizer<','> tokenizer(text);
    std::vector<const char*> starts;
    (void)tokenizer.next_record(
        [&starts](std::size_t, const std::string_view f) {
            starts.push_back(f.data());
        });
    ASSERT_EQ(starts.size(), 2u);
    EXPECT_EQ(starts[0], text.data());
    EXPECT_EQ(starts[1], text.data() + 4);
}

TEST(TokenizerTest, FieldIndexesCountFromZero) {
    CSVReader::detail::Tokenizer<';'> tokenizer("a;b;c\n");
    std::vector<std::size_t> indexes;
    EXPECT_EQ(tokenizer.next_record(
                  [&indexes](const std::size_t i, std::string_view) {
                      indexes.push_back(i);
                  }),
              3u);
    EXPECT_EQ(indexes, (std::vector<std::size_t>{0, 1, 2}));
}

TEST(TokenizerTest, RewindStartsAgain) {
    CSVReader::detail::Tokenizer<','> tokenizer("a\nb\n");
    const auto first = [&tokenizer] {
        std::string out;
        (void)tokenizer.next_record(
            [&out](std::size_t, const std::string_view f) { out = f; });
        return out;
    };
    EXPECT_EQ(first(), "a");
    EXPECT_EQ(first(), "b");
    tokenizer.rewind();
    EXPECT_EQ(first(), "a");
}

TEST(TokenizerTest, HighAndNulBytes) {
    using namespace std::string_view_literals;
    EXPECT_EQ(tokenize_all("\xFF,x\0y\n"sv),
              (std::vector<Fields>{{"\xFF", std::string("x\0y", 3)}}));
}

TEST(TokenizerTest, MatchesCSVParserOnRandomText) {
    std::mt19937 gen(2718);
    const std::string alphabet =
        std::string("ab1,,\"\"\n\r \t;") + '\0' + "\xFF";
    std::uniform_int_distribution<std::size_t> len(0, 120);
    std::uniform_int_distribution<std::size_t> pick(0, alphabet.size() - 1);
    for (int i = 0; i < 2000; ++i) {
        std::string text;
        const auto n = len(gen);
        for (std::size_t k = 0; k < n; ++k) text += alphabet[pick(gen)];
        EXPECT_EQ(tokenize_all(text), parse_all(text)) << "iteration " << i;
    }
}
