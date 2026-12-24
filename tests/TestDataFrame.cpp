#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <format>
#include <fstream>
#include <functional>
#include <iterator>
#include <limits>
#include <optional>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "TestHelpers.hpp"
#include "csvreader/csvreader.hpp"

using CSVReader::AnyColumn;
using CSVReader::col;
using CSVReader::col_ct;
using CSVReader::col_idx;
using CSVReader::Column;
using CSVReader::DataFrame;
using CSVReader::DType;
using CSVReader::Error;
using CSVReader::RaggedRows;
using CSVReader::ReadOptions;
using namespace std::string_literals;

using IntCol = Column<std::int64_t>;
using DblCol = Column<double>;
using BoolCol = Column<bool>;
using StrCol = Column<std::string>;
using OptI = std::optional<std::int64_t>;
using OptD = std::optional<double>;
using OptS = std::optional<std::string>;
using OptB = std::optional<bool>;
using Names = std::vector<std::string>;
using Shape = std::pair<std::size_t, std::size_t>;

static DataFrame read_ok(const std::string& path, const ReadOptions& opt = {}) {
    auto df = CSVReader::read(path, opt);
    EXPECT_TRUE(df.has_value()) << (df ? "" : df.error().message);
    return df ? std::move(*df) : DataFrame{};
}

static DataFrame read_text(const std::string_view text,
                           const ReadOptions& opt = {}) {
    const TempCsv f(text);
    return read_ok(f.path(), opt);
}

static Error read_error(const std::string_view text,
                        const ReadOptions& opt = {}) {
    const TempCsv f(text);
    auto df = CSVReader::read(f.path(), opt);
    EXPECT_FALSE(df.has_value());
    return df ? Error{Error::Kind::InvalidArgument, "read succeeded"}
              : df.error();
}

static DataFrame small_frame() {
    std::vector<AnyColumn> cols;
    cols.emplace_back(
        IntCol("id", std::vector<std::int64_t>{1, 2, 3, 4, 5, 6}));
    cols.emplace_back(DblCol(
        "score", std::vector<OptD>{1.5, std::nullopt, 3.5, 4.5, 5.5, 6.5}));
    cols.emplace_back(StrCol(
        "name", std::vector<OptS>{"a"s, "b"s, "c"s, std::nullopt, "e"s, "f"s}));
    return DataFrame(std::move(cols));
}

TEST(DataFrameConstructTest, DefaultIsEmpty) {
    const DataFrame df;
    EXPECT_EQ(df.shape(), (Shape{0, 0}));
    EXPECT_TRUE(df.empty());
    EXPECT_TRUE(df.columns().empty());
    EXPECT_TRUE(df.dtypes().empty());
}

TEST(DataFrameConstructTest, FromColumns) {
    const auto df = small_frame();
    EXPECT_EQ(df.shape(), (Shape{6, 3}));
    EXPECT_EQ(df.num_rows(), 6u);
    EXPECT_EQ(df.num_columns(), 3u);
    EXPECT_FALSE(df.empty());
    EXPECT_EQ(df.columns(), (Names{"id", "score", "name"}));
    EXPECT_EQ(df.dtypes(),
              (std::vector{DType::Int64, DType::Double, DType::String}));
}

TEST(DataFrameConstructTest, MismatchedLengthsThrow) {
    std::vector<AnyColumn> cols;
    cols.emplace_back(IntCol("a", std::vector<std::int64_t>{1, 2}));
    cols.emplace_back(IntCol("b", std::vector<std::int64_t>{1}));
    EXPECT_THROW(DataFrame(std::move(cols)), std::invalid_argument);
}

TEST(DataFrameConstructTest, DuplicateNamesThrow) {
    std::vector<AnyColumn> cols;
    cols.emplace_back(IntCol("a", std::vector<std::int64_t>{1}));
    cols.emplace_back(DblCol("a", std::vector{1.0}));
    EXPECT_THROW(DataFrame(std::move(cols)), std::invalid_argument);
}

TEST(DataFrameConstructTest, ColumnsWithNoRows) {
    std::vector<AnyColumn> cols;
    cols.emplace_back(IntCol("a"));
    cols.emplace_back(StrCol("b"));
    const DataFrame df(std::move(cols));
    EXPECT_EQ(df.shape(), (Shape{0, 2}));
    EXPECT_TRUE(df.empty());
}

TEST(DataFrameAccessTest, TypedGet) {
    const auto df = small_frame();
    const auto* id = df.get<std::int64_t>("id");
    ASSERT_NE(id, nullptr);
    EXPECT_EQ((*id)[2], OptI{3});
    EXPECT_EQ(df.get<double>("id"), nullptr);
    EXPECT_EQ(df.get<std::int64_t>("missing"), nullptr);
    EXPECT_EQ(df.get<std::string>("ID"), nullptr);
}

TEST(DataFrameAccessTest, UntypedColumn) {
    const auto df = small_frame();
    const auto* c = df.column("score");
    ASSERT_NE(c, nullptr);
    EXPECT_EQ(CSVReader::dtype_of(*c), DType::Double);
    EXPECT_EQ(CSVReader::name_of(*c), "score");
    EXPECT_EQ(CSVReader::size_of(*c), 6u);
    EXPECT_EQ(df.column("nope"), nullptr);
}

TEST(DataFrameAccessTest, Contains) {
    const auto df = small_frame();
    EXPECT_TRUE(df.contains("name"));
    EXPECT_FALSE(df.contains("Name"));
    EXPECT_FALSE(df.contains(""));
}

TEST(DataFrameAccessTest, LookupWithStringViewOfLongerString) {
    const auto df = small_frame();
    const std::string padded = "scoreXYZ";
    EXPECT_NE(df.column(std::string_view(padded).substr(0, 5)), nullptr);
}

TEST(DataFrameHeadTailTest, HeadDefaultsToFive) {
    const auto h = small_frame().head();
    EXPECT_EQ(h.shape(), (Shape{5, 3}));
    EXPECT_EQ((column_of<std::int64_t>(h, "id"))[4], OptI{5});
}

TEST(DataFrameHeadTailTest, HeadZeroKeepsColumns) {
    const auto h = small_frame().head(0);
    EXPECT_EQ(h.shape(), (Shape{0, 3}));
    EXPECT_EQ(h.columns(), (Names{"id", "score", "name"}));
    EXPECT_EQ(h.dtypes(),
              (std::vector{DType::Int64, DType::Double, DType::String}));
}

TEST(DataFrameHeadTailTest, LargerThanRowsGivesAll) {
    const auto df = small_frame();
    EXPECT_EQ(df.head(100).num_rows(), 6u);
    EXPECT_EQ(df.tail(100).num_rows(), 6u);
}

TEST(DataFrameHeadTailTest, TailTakesLastRows) {
    const auto t = small_frame().tail(2);
    ASSERT_EQ(t.num_rows(), 2u);
    EXPECT_EQ((column_of<std::int64_t>(t, "id"))[0], OptI{5});
    EXPECT_EQ((column_of<std::int64_t>(t, "id"))[1], OptI{6});
}

TEST(DataFrameHeadTailTest, NullsSurviveSlicing) {
    const auto df = small_frame();
    const auto h = df.head(2);
    EXPECT_TRUE(column_of<double>(h, "score").is_null(1));
    EXPECT_EQ(column_of<double>(h, "score").null_count(), 1u);
    const auto t = df.tail(3);
    EXPECT_TRUE(column_of<std::string>(t, "name").is_null(0));
    EXPECT_EQ(column_of<double>(t, "score").null_count(), 0u);
}

TEST(DataFrameHeadTailTest, OnEmptyFrame) {
    const DataFrame df;
    EXPECT_EQ(df.head().shape(), (Shape{0, 0}));
    EXPECT_EQ(df.tail(3).shape(), (Shape{0, 0}));
}

TEST(DataFrameHeadTailTest, OriginalUnchanged) {
    const auto df = small_frame();
    (void)df.head(1);
    (void)df.tail(1);
    EXPECT_EQ(df.num_rows(), 6u);
}

TEST(DataFrameSelectTest, KeepsRequestedOrder) {
    const auto s = small_frame().select({"name", "id"});
    ASSERT_TRUE(s.has_value());
    EXPECT_EQ(s->columns(), (Names{"name", "id"}));
    EXPECT_EQ(s->num_rows(), 6u);
    EXPECT_EQ(s->dtypes(), (std::vector{DType::String, DType::Int64}));
}

TEST(DataFrameSelectTest, FromVectorOfStrings) {
    const Names wanted{"score"};
    const auto s = small_frame().select(wanted);
    ASSERT_TRUE(s.has_value());
    EXPECT_EQ(s->columns(), wanted);
    EXPECT_TRUE(column_of<double>(*s, "score").is_null(1));
}

TEST(DataFrameSelectTest, MissingColumnIsError) {
    const auto s = small_frame().select({"id", "nope"});
    ASSERT_FALSE(s.has_value());
    EXPECT_EQ(s.error().kind, Error::Kind::UnknownColumn);
    EXPECT_NE(s.error().message.find("nope"), std::string::npos);
}

TEST(DataFrameSelectTest, DuplicateColumnIsError) {
    const auto s = small_frame().select({"id", "id"});
    ASSERT_FALSE(s.has_value());
    EXPECT_EQ(s.error().kind, Error::Kind::InvalidArgument);
}

TEST(DataFrameSelectTest, SelectedColumnsAreCopies) {
    const auto df = small_frame();
    auto s = df.select({"id"});
    ASSERT_TRUE(s.has_value());
    *s = DataFrame{};
    EXPECT_EQ(column_of<std::int64_t>(df, "id").size(), 6u);
}

TEST(DataFrameFilterTest, IntComparison) {
    const auto f = small_frame().filter(col("id").cmp_gt(4));
    EXPECT_EQ(f.num_rows(), 2u);
    EXPECT_EQ((column_of<std::int64_t>(f, "id"))[0], OptI{5});
}

TEST(DataFrameFilterTest, DoubleComparison) {
    const auto f = small_frame().filter(col("score").cmp_ge(4.5));
    EXPECT_EQ(f.num_rows(), 3u);
}

TEST(DataFrameFilterTest, StringComparison) {
    const auto f = small_frame().filter(col("name").cmp_eq("c"s));
    ASSERT_EQ(f.num_rows(), 1u);
    EXPECT_EQ((column_of<std::int64_t>(f, "id"))[0], OptI{3});
}

TEST(DataFrameFilterTest, NullsNeverMatchComparisons) {
    const auto df = small_frame();
    EXPECT_EQ(df.filter(col("score").cmp_gt(0.0)).num_rows(), 5u);
    EXPECT_EQ(df.filter(col("name").cmp_ne("zzz"s)).num_rows(), 5u);
    EXPECT_EQ(df.filter(col("name").cmp_eq(""s)).num_rows(), 0u);
    EXPECT_EQ(df.filter(!col("score").cmp_gt(0.0)).num_rows(), 1u);
    EXPECT_EQ(df.filter(!col("name").cmp_eq("a"s)).num_rows(), 5u);
}

TEST(DataFrameFilterTest, EmptyStringIsNotNull) {
    std::vector<AnyColumn> cols;
    cols.emplace_back(StrCol("s", std::vector<OptS>{""s, std::nullopt}));
    const DataFrame df(std::move(cols));
    EXPECT_EQ(df.filter(col("s").cmp_eq(""s)).num_rows(), 1u);
}

TEST(DataFrameFilterTest, KeepsColumnsTypesAndNulls) {
    const auto f = small_frame().filter(col("id").cmp_le(4));
    EXPECT_EQ(f.columns(), (Names{"id", "score", "name"}));
    EXPECT_EQ(f.dtypes(),
              (std::vector{DType::Int64, DType::Double, DType::String}));
    EXPECT_TRUE(column_of<double>(f, "score").is_null(1));
    EXPECT_TRUE(column_of<std::string>(f, "name").is_null(3));
}

TEST(DataFrameFilterTest, NoMatchesKeepsColumns) {
    const auto f = small_frame().filter(col("id").cmp_gt(100));
    EXPECT_EQ(f.shape(), (Shape{0, 3}));
    EXPECT_EQ(f.columns(), (Names{"id", "score", "name"}));
}

TEST(DataFrameFilterTest, CombinedPredicates) {
    const auto f =
        small_frame().filter(col("id").cmp_gt(1) && col("id").cmp_lt(5) &&
                             !col("name").cmp_eq("b"s));
    EXPECT_EQ(f.num_rows(), 2u);
}

TEST(DataFrameFilterTest, CompileTimeAndIndexSelectors) {
    const auto df = small_frame();
    EXPECT_EQ(df.filter(col_ct<"id">().cmp_eq(2)).num_rows(), 1u);
    EXPECT_EQ(df.filter(col_idx(0).cmp_eq(2)).num_rows(), 1u);
    EXPECT_EQ(df.filter(col("missing").cmp_eq(2)).num_rows(), 0u);
}

TEST(DataFrameFilterTest, DoublesRoundTripExactly) {
    std::vector<AnyColumn> cols;
    cols.emplace_back(DblCol("x", std::vector{0.1, 0.2 + 0.1, 1e-300, 1e300}));
    const DataFrame df(std::move(cols));
    EXPECT_EQ(df.filter(col("x").cmp_eq(0.1)).num_rows(), 1u);
    EXPECT_EQ(df.filter(col("x").cmp_eq(0.2 + 0.1)).num_rows(), 1u);
    EXPECT_EQ(df.filter(col("x").cmp_eq(1e-300)).num_rows(), 1u);
    EXPECT_EQ(df.filter(col("x").cmp_eq(1e300)).num_rows(), 1u);
}

TEST(DataFrameFilterTest, Int64ExtremesCompareExactly) {
    constexpr auto hi = std::numeric_limits<std::int64_t>::max();
    constexpr auto lo = std::numeric_limits<std::int64_t>::min();
    std::vector<AnyColumn> cols;
    cols.emplace_back(IntCol("x", std::vector<std::int64_t>{hi, lo, 0}));
    const DataFrame df(std::move(cols));
    EXPECT_EQ(df.filter(col("x").cmp_eq(hi)).num_rows(), 1u);
    EXPECT_EQ(df.filter(col("x").cmp_eq(lo)).num_rows(), 1u);
}

TEST(DataFrameFilterTest, BoolColumnComparesAsText) {
    std::vector<AnyColumn> cols;
    cols.emplace_back(BoolCol(
        "flag", std::vector<std::optional<bool>>{true, false, std::nullopt}));
    const DataFrame df(std::move(cols));
    EXPECT_EQ(df.filter(col("flag").cmp_eq("true"s)).num_rows(), 1u);
    EXPECT_EQ(df.filter(col("flag").cmp_eq("false"s)).num_rows(), 1u);
}

TEST(DataFrameFilterTest, PredicateSeesColumnNames) {
    const auto df = small_frame();
    std::vector<std::string> seen;
    (void)df.head(1).filter([&seen](const CSVReader::RowView& rv) {
        for (const auto& n : *rv.get_headers_ptr()) seen.push_back(n);
        return true;
    });
    EXPECT_EQ(seen, (Names{"id", "score", "name"}));
}

TEST(DataFrameFilterTest, OnEmptyFrame) {
    EXPECT_EQ(DataFrame{}.filter(col("x").cmp_eq(1)).shape(), (Shape{0, 0}));
}

TEST(ReadTest, Basic) {
    const auto df = read_ok(dataFile("test_basic.csv"));
    EXPECT_EQ(df.shape(), (Shape{3, 3}));
    EXPECT_EQ(df.columns(), (Names{"id", "score", "name"}));
    EXPECT_EQ(df.dtypes(),
              (std::vector{DType::Int64, DType::Double, DType::String}));
    EXPECT_EQ((column_of<double>(df, "score"))[2], OptD{75.25});
    EXPECT_EQ((column_of<std::string>(df, "name"))[1], OptS{"Bob"});
}

TEST(ReadTest, Housing) {
    const auto df = read_ok(dataFile("housing.csv"));
    EXPECT_EQ(df.shape(), (Shape{545, 13}));
    EXPECT_EQ(
        df.dtypes(),
        (std::vector{DType::Int64, DType::Int64, DType::Int64, DType::Int64,
                     DType::Int64, DType::String, DType::String, DType::String,
                     DType::String, DType::String, DType::Int64, DType::String,
                     DType::String}));
    EXPECT_EQ((column_of<std::int64_t>(df, "price"))[0], OptI{13300000});
    EXPECT_EQ(column_of<std::int64_t>(df, "price").null_count(), 0u);
}

TEST(ReadTest, MixedWithNulls) {
    const auto df = read_ok(dataFile("test_mixed.csv"));
    EXPECT_EQ(df.dtypes(), (std::vector{DType::Int64, DType::Bool,
                                        DType::Double, DType::String}));
    EXPECT_TRUE(column_of<bool>(df, "active").is_null(3));
    EXPECT_EQ((column_of<bool>(df, "active"))[1], std::optional{false});
    EXPECT_TRUE(column_of<double>(df, "score").is_null(1));
    EXPECT_TRUE(column_of<std::string>(df, "name").is_null(2));
    EXPECT_EQ(column_of<double>(df, "score").null_count(), 1u);
}

TEST(ReadTest, QuotedFields) {
    const auto df = read_ok(dataFile("test_quotes.csv"));
    const auto* comment = df.get<std::string>("comment");
    ASSERT_NE(comment, nullptr);
    EXPECT_EQ((*comment)[0], OptS{"Hello, world"});
    EXPECT_EQ((*comment)[1], OptS{"He said \"Hi!\""});
}

TEST(ReadTest, NoHeader) {
    ReadOptions opt;
    opt.has_header = false;
    const auto df = read_ok(dataFile("test_no_header.csv"), opt);
    EXPECT_EQ(df.shape(), (Shape{3, 3}));
    EXPECT_EQ(df.columns(), (Names{"0", "1", "2"}));
    EXPECT_EQ((column_of<std::int64_t>(df, "2"))[2], OptI{90});
}

TEST(ReadTest, MissingFile) {
    const auto df = CSVReader::read("/definitely/not/here.csv");
    ASSERT_FALSE(df.has_value());
    EXPECT_EQ(df.error().kind, Error::Kind::FileNotFound);
}

TEST(ReadTest, UnsupportedDelimiter) {
    ReadOptions opt;
    opt.delimiter = '#';
    const auto df = CSVReader::read(dataFile("test_basic.csv"), opt);
    ASSERT_FALSE(df.has_value());
    EXPECT_EQ(df.error().kind, Error::Kind::UnsupportedDelimiter);
}

TEST(ReadTest, SupportedDelimiters) {
    for (const char d : {';', '\t', '|'}) {
        ReadOptions opt;
        opt.delimiter = d;
        const std::string text = std::format("a{}b\n1{}x\n", d, d);
        const auto df = read_text(text, opt);
        EXPECT_EQ(df.columns(), (Names{"a", "b"})) << "delimiter " << d;
        EXPECT_EQ(df.dtypes(), (std::vector{DType::Int64, DType::String}));
    }
}

TEST(ReadTest, CommaIsDataWithOtherDelimiter) {
    ReadOptions opt;
    opt.delimiter = ';';
    const auto df = read_text("a;b\n1,5;x\n", opt);
    EXPECT_EQ((column_of<std::string>(df, "a"))[0], OptS{"1,5"});
}

TEST(ReadTest, CrlfAndBom) {
    const auto df = read_text("\xEF\xBB\xBFid,name\r\n1,Ann\r\n2,Bo\r\n");
    EXPECT_EQ(df.columns(), (Names{"id", "name"}));
    EXPECT_EQ(df.dtypes(), (std::vector{DType::Int64, DType::String}));
    EXPECT_EQ((column_of<std::string>(df, "name"))[1], OptS{"Bo"});
}

TEST(ReadTest, MultilineQuotedField) {
    const auto df = read_text("id,text\n1,\"a\nb\"\n2,c\n");
    EXPECT_EQ(df.num_rows(), 2u);
    EXPECT_EQ((column_of<std::string>(df, "text"))[0], OptS{"a\nb"});
}

TEST(ReadTest, BlankLinesIgnored) {
    const auto df = read_text("a\n\n1\n\n2\n\n");
    EXPECT_EQ(df.num_rows(), 2u);
}

TEST(ReadEmptyTest, EmptyFileIsError) {
    EXPECT_EQ(read_error("").kind, Error::Kind::EmptyFile);
}

TEST(ReadEmptyTest, BlankLinesOnlyIsError) {
    EXPECT_EQ(read_error("\n\r\n\n").kind, Error::Kind::EmptyFile);
}

TEST(ReadEmptyTest, EmptyFileWithoutHeaderIsError) {
    ReadOptions opt;
    opt.has_header = false;
    EXPECT_EQ(read_error("", opt).kind, Error::Kind::EmptyFile);
}

TEST(ReadEmptyTest, HeaderOnly) {
    const auto df = read_text("a,b\n");
    EXPECT_EQ(df.shape(), (Shape{0, 2}));
    EXPECT_EQ(df.columns(), (Names{"a", "b"}));
    EXPECT_EQ(df.dtypes(), (std::vector{DType::String, DType::String}));
    EXPECT_TRUE(df.empty());
}

TEST(ReadNamesTest, DuplicateHeadersAreRenamed) {
    const auto df = read_text("a,a,b,a\n1,2,3,4\n");
    EXPECT_EQ(df.columns(), (Names{"a", "a.1", "b", "a.2"}));
    EXPECT_EQ((column_of<std::int64_t>(df, "a.2"))[0], OptI{4});
}

TEST(ReadNamesTest, RenamingSkipsTakenNames) {
    const auto df = read_text("a,a.1,a\n1,2,3\n");
    EXPECT_EQ(df.columns(), (Names{"a", "a.1", "a.2"}));
}

TEST(ReadNamesTest, EmptyHeaderGetsPlaceholder) {
    const auto df = read_text(",b,\n1,2,3\n");
    EXPECT_EQ(df.columns(), (Names{"Unnamed: 0", "b", "Unnamed: 2"}));
}

TEST(ReadNamesTest, HeaderWhitespaceIsKept) {
    const auto df = read_text(" a ,b\n1,2\n");
    EXPECT_TRUE(df.contains(" a "));
    EXPECT_FALSE(df.contains("a"));
}

TEST(ReadInferTest, IntsAndDoublesWidenToDouble) {
    const auto df = read_text("x\n1\n2.5\n3\n");
    EXPECT_EQ(df.dtypes(), (std::vector{DType::Double}));
    EXPECT_EQ((column_of<double>(df, "x"))[0], OptD{1.0});
}

TEST(ReadInferTest, AnyTextMakesString) {
    const auto df = read_text("x\n1\n2\nthree\n");
    EXPECT_EQ(df.dtypes(), (std::vector{DType::String}));
    EXPECT_EQ((column_of<std::string>(df, "x"))[0], OptS{"1"});
}

TEST(ReadInferTest, BoolAndNumberMakeString) {
    const auto df = read_text("x\ntrue\n1\n");
    EXPECT_EQ(df.dtypes(), (std::vector{DType::String}));
}

TEST(ReadInferTest, ZeroOneColumnIsInt) {
    const auto df = read_text("x\n0\n1\n1\n");
    EXPECT_EQ(df.dtypes(), (std::vector{DType::Int64}));
}

TEST(ReadInferTest, Int64OverflowBecomesDouble) {
    const auto df = read_text("x\n1\n9223372036854775808\n");
    EXPECT_EQ(df.dtypes(), (std::vector{DType::Double}));
}

TEST(ReadInferTest, Int64LimitsStayInt) {
    const auto df = read_text("x\n9223372036854775807\n-9223372036854775808\n");
    EXPECT_EQ(df.dtypes(), (std::vector{DType::Int64}));
    EXPECT_EQ((column_of<std::int64_t>(df, "x"))[1],
              OptI{std::numeric_limits<std::int64_t>::min()});
}

TEST(ReadInferTest, OutOfRangeDoubleMakesString) {
    const auto df = read_text("x\n1.5\n1e400\n");
    EXPECT_EQ(df.dtypes(), (std::vector{DType::String}));
}

TEST(ReadInferTest, AllNullColumnIsStringOfNulls) {
    const auto df = read_text("a,b\n1,\n2,NA\n3,null\n");
    EXPECT_EQ(df.dtypes(), (std::vector{DType::Int64, DType::String}));
    EXPECT_EQ(column_of<std::string>(df, "b").null_count(), 3u);
}

TEST(ReadInferTest, NumbersWithWhitespaceAreTrimmed) {
    const auto df = read_text("x,s\n 42 ,  hi \n");
    EXPECT_EQ((column_of<std::int64_t>(df, "x"))[0], OptI{42});
    EXPECT_EQ((column_of<std::string>(df, "s"))[0], OptS{"  hi "});
}

TEST(ReadInferTest, LeadingZerosParseAsInt) {
    const auto df = read_text("zip\n007\n123\n");
    EXPECT_EQ((column_of<std::int64_t>(df, "zip"))[0], OptI{7});
}

TEST(ReadInferTest, SampledInferenceStillHandlesLateText) {
    ReadOptions opt;
    opt.infer_rows = 1;
    const auto df = read_text("x\n1\n2\noops\n", opt);
    EXPECT_EQ(df.dtypes(), (std::vector{DType::String}));
    EXPECT_EQ((column_of<std::string>(df, "x"))[2], OptS{"oops"});
}

TEST(ReadInferTest, SampledInferenceStillHandlesLateDouble) {
    ReadOptions opt;
    opt.infer_rows = 2;
    const auto df = read_text("x\n1\n2\n3.5\n", opt);
    EXPECT_EQ(df.dtypes(), (std::vector{DType::Double}));
}

TEST(ReadInferTest, SampleLargerThanFile) {
    ReadOptions opt;
    opt.infer_rows = 1000;
    const auto df = read_text("x\n1\n2\n", opt);
    EXPECT_EQ(df.dtypes(), (std::vector{DType::Int64}));
}

TEST(ReadInferTest, SampleOfOnlyNullsThenValues) {
    ReadOptions opt;
    opt.infer_rows = 2;
    const auto df = read_text("x\nNA\nnull\n5\n", opt);
    EXPECT_EQ(df.dtypes(), (std::vector{DType::Int64}));
    EXPECT_EQ(column_of<std::int64_t>(df, "x").null_count(), 2u);
}

TEST(ReadNullTest, DefaultTokens) {
    const auto df = read_text("x\n1\nNA\nN/A\nNaN\nnan\nnull\nNULL\n\n2\n");
    EXPECT_EQ(df.num_rows(), 8u);
    EXPECT_EQ(column_of<std::int64_t>(df, "x").null_count(), 6u);
}

TEST(ReadNullTest, QuotedEmptyIsNullToo) {
    const auto df = read_text("x,y\n1,\"\"\n2,b\n");
    EXPECT_TRUE(column_of<std::string>(df, "y").is_null(0));
}

TEST(ReadNullTest, CustomTokens) {
    ReadOptions opt;
    opt.null_tokens = {"-"};
    const auto df = read_text("n,s\n1,\n-,x\n", opt);
    EXPECT_EQ(df.dtypes(), (std::vector{DType::Int64, DType::String}));
    EXPECT_TRUE(column_of<std::int64_t>(df, "n").is_null(1));
    EXPECT_FALSE(column_of<std::string>(df, "s").is_null(0));
    EXPECT_EQ((column_of<std::string>(df, "s"))[0], OptS{""});
}

TEST(ReadNullTest, NoTokensMeansNoNulls) {
    ReadOptions opt;
    opt.null_tokens = {};
    const auto df = read_text("x\n1\n\nNA\n", opt);
    EXPECT_EQ(df.num_rows(), 2u);
    EXPECT_EQ(df.dtypes(), (std::vector{DType::String}));
    EXPECT_EQ(column_of<std::string>(df, "x").null_count(), 0u);
}

TEST(ReadNullTest, QuotedNullTokenIsNull) {
    const auto df = read_text("x\n\"NA\"\n1\n");
    EXPECT_TRUE(column_of<std::int64_t>(df, "x").is_null(0));
}

TEST(ReadOverrideTest, ForceStringKeepsText) {
    ReadOptions opt;
    opt.dtypes = {{"zip", DType::String}};
    const auto df = read_text("zip,n\n007,1\n", opt);
    EXPECT_EQ((column_of<std::string>(df, "zip"))[0], OptS{"007"});
    EXPECT_EQ(df.dtypes(), (std::vector{DType::String, DType::Int64}));
}

TEST(ReadOverrideTest, ForceDoubleOnInts) {
    ReadOptions opt;
    opt.dtypes = {{"x", DType::Double}};
    const auto df = read_text("x\n1\n2\n", opt);
    EXPECT_EQ(df.dtypes(), (std::vector{DType::Double}));
}

TEST(ReadOverrideTest, ForcedTypeKeepsNulls) {
    ReadOptions opt;
    opt.dtypes = {{"x", DType::Int64}};
    const auto df = read_text("x\n1\nNA\n", opt);
    EXPECT_TRUE(column_of<std::int64_t>(df, "x").is_null(1));
}

TEST(ReadOverrideTest, MismatchIsErrorWithRow) {
    ReadOptions opt;
    opt.dtypes = {{"x", DType::Int64}};
    const auto e = read_error("x\n1\n2\nthree\n", opt);
    EXPECT_EQ(e.kind, Error::Kind::TypeMismatch);
    EXPECT_EQ(e.row, std::optional<std::size_t>{2});
    EXPECT_NE(e.message.find("three"), std::string::npos);
}

TEST(ReadOverrideTest, ForceBoolRejectsZeroOne) {
    ReadOptions opt;
    opt.dtypes = {{"x", DType::Bool}};
    EXPECT_EQ(read_error("x\n1\n0\n", opt).kind, Error::Kind::TypeMismatch);
}

TEST(ReadOverrideTest, UnknownColumnIsError) {
    ReadOptions opt;
    opt.dtypes = {{"nope", DType::Int64}};
    EXPECT_EQ(read_error("x\n1\n", opt).kind, Error::Kind::UnknownColumn);
}

TEST(ReadOverrideTest, NullTypeIsInvalid) {
    ReadOptions opt;
    opt.dtypes = {{"x", DType::Null}};
    EXPECT_EQ(read_error("x\n1\n", opt).kind, Error::Kind::InvalidArgument);
}

TEST(ReadOverrideTest, OverrideUsesRenamedName) {
    ReadOptions opt;
    opt.dtypes = {{"a.1", DType::String}};
    const auto df = read_text("a,a\n1,2\n", opt);
    EXPECT_EQ(df.dtypes(), (std::vector{DType::Int64, DType::String}));
}

TEST(ReadRaggedTest, ShortRowIsErrorByDefault) {
    const auto e = read_error("a,b,c\n1,2,3\n4,5\n");
    EXPECT_EQ(e.kind, Error::Kind::RaggedRow);
    EXPECT_EQ(e.row, std::optional<std::size_t>{1});
}

TEST(ReadRaggedTest, LongRowIsErrorByDefault) {
    EXPECT_EQ(read_error("a,b\n1,2,3\n").kind, Error::Kind::RaggedRow);
}

TEST(ReadRaggedTest, PadWithNull) {
    ReadOptions opt;
    opt.ragged = RaggedRows::PadWithNull;
    const auto df = read_text("a,b,c\n1,2,3\n4\n", opt);
    EXPECT_EQ(df.shape(), (Shape{2, 3}));
    EXPECT_EQ(df.dtypes(),
              (std::vector{DType::Int64, DType::Int64, DType::Int64}));
    EXPECT_TRUE(column_of<std::int64_t>(df, "b").is_null(1));
    EXPECT_TRUE(column_of<std::int64_t>(df, "c").is_null(1));
}

TEST(ReadRaggedTest, PaddingIsNullEvenWithoutEmptyToken) {
    ReadOptions opt;
    opt.ragged = RaggedRows::PadWithNull;
    opt.null_tokens = {};
    const auto df = read_text("a,b\nx,y\nz\n", opt);
    EXPECT_TRUE(column_of<std::string>(df, "b").is_null(1));
}

TEST(ReadRaggedTest, PadWithNullStillRejectsLongRows) {
    ReadOptions opt;
    opt.ragged = RaggedRows::PadWithNull;
    EXPECT_EQ(read_error("a,b\n1,2,3\n", opt).kind, Error::Kind::RaggedRow);
}

TEST(ReadRaggedTest, NoHeaderWidthComesFromFirstRow) {
    ReadOptions opt;
    opt.has_header = false;
    EXPECT_EQ(read_error("1,2\n3,4,5\n", opt).kind, Error::Kind::RaggedRow);
}

TEST(ReadTest, ManyRows) {
    std::string text = "id,value,label\n";
    for (int i = 0; i < 20'000; ++i)
        text += std::format("{},{},{}\n", i, i % 7 == 0 ? "" : "1.5",
                            i % 2 ? "odd" : "even");
    const auto df = read_text(text);
    EXPECT_EQ(df.shape(), (Shape{20'000, 3}));
    EXPECT_EQ(df.dtypes(),
              (std::vector{DType::Int64, DType::Double, DType::String}));
    EXPECT_EQ(column_of<double>(df, "value").null_count(), 2858u);
    EXPECT_EQ(column_of<std::int64_t>(df, "id").sum(), 199'990'000);
}

TEST(ReadTest, EndToEndReadFilterSelect) {
    const auto df = read_ok(dataFile("housing.csv"));
    const auto big = df.filter(col("bedrooms").cmp_ge(5) &&
                               col("furnishingstatus").cmp_eq("furnished"s));
    const auto s = big.select({"price", "bedrooms"});
    ASSERT_TRUE(s.has_value());
    EXPECT_EQ(s->num_columns(), 2u);
    EXPECT_GT(s->num_rows(), 0u);
    EXPECT_LT(s->num_rows(), df.num_rows());
    EXPECT_GE(*column_of<std::int64_t>(*s, "bedrooms").min(), 5);
}

TEST(ReadInferTest, SampleOfOnlyNullsThenText) {
    ReadOptions opt;
    opt.infer_rows = 1;
    const auto df = read_text("x\nNA\nhello\n", opt);
    EXPECT_EQ(df.dtypes(), (std::vector{DType::String}));
    EXPECT_EQ((column_of<std::string>(df, "x"))[1], OptS{"hello"});
}

TEST(ReadInferTest, SampledBoolThenNumberBecomesString) {
    ReadOptions opt;
    opt.infer_rows = 1;
    const auto df = read_text("x\ntrue\n1\n", opt);
    EXPECT_EQ(df.dtypes(), (std::vector{DType::String}));
}

static const Names numeric_labels{"count", "mean", "std", "min",
                                  "25%",   "50%",  "75%", "max"};

static Names labels_of(const DataFrame& d, const std::string_view name) {
    Names out;
    for (const auto& v : column_of<std::string>(d, name).values())
        out.push_back(v);
    return out;
}

TEST(DataFrameDescribeTest, NumericColumnsOnly) {
    const auto d = small_frame().describe();
    EXPECT_EQ(d.columns(), (Names{"statistic", "id", "score"}));
    EXPECT_EQ(d.dtypes(),
              (std::vector{DType::String, DType::Double, DType::Double}));
    EXPECT_EQ(d.num_rows(), 8u);
    EXPECT_EQ(labels_of(d, "statistic"), numeric_labels);
}

TEST(DataFrameDescribeTest, IntColumnValues) {
    const auto described = small_frame().describe();
    const auto& id = column_of<double>(described, "id");
    EXPECT_EQ(id[0], OptD{6.0});
    EXPECT_EQ(id[1], OptD{3.5});
    EXPECT_NEAR(*id[2], std::sqrt(3.5), 1e-12);
    EXPECT_EQ(id[3], OptD{1.0});
    EXPECT_EQ(id[4], OptD{2.25});
    EXPECT_EQ(id[5], OptD{3.5});
    EXPECT_EQ(id[6], OptD{4.75});
    EXPECT_EQ(id[7], OptD{6.0});
}

TEST(DataFrameDescribeTest, DoubleColumnSkipsNulls) {
    const auto described = small_frame().describe();
    const auto& score = column_of<double>(described, "score");
    EXPECT_EQ(score[0], OptD{5.0});
    EXPECT_DOUBLE_EQ(*score[1], 4.3);
    EXPECT_NEAR(*score[2], std::sqrt(3.7), 1e-12);
    EXPECT_EQ(score[3], OptD{1.5});
    EXPECT_EQ(score[4], OptD{3.5});
    EXPECT_EQ(score[5], OptD{4.5});
    EXPECT_EQ(score[6], OptD{5.5});
    EXPECT_EQ(score[7], OptD{6.5});
}

TEST(DataFrameDescribeTest, AllNullNumericColumn) {
    std::vector<AnyColumn> cols;
    cols.emplace_back(
        DblCol("x", std::vector<OptD>{std::nullopt, std::nullopt}));
    const auto described = DataFrame(std::move(cols)).describe();
    const auto& x = column_of<double>(described, "x");
    EXPECT_EQ(x[0], OptD{0.0});
    for (std::size_t r = 1; r < 8; ++r) EXPECT_TRUE(x.is_null(r)) << r;
}

TEST(DataFrameDescribeTest, SingleValueHasNoStd) {
    std::vector<AnyColumn> cols;
    cols.emplace_back(IntCol("x", std::vector<std::int64_t>{7}));
    const auto described = DataFrame(std::move(cols)).describe();
    const auto& x = column_of<double>(described, "x");
    EXPECT_EQ(x[0], OptD{1.0});
    EXPECT_TRUE(x.is_null(2));
    for (const std::size_t r : {1u, 3u, 4u, 5u, 6u, 7u}) {
        EXPECT_EQ(x[r], OptD{7.0}) << r;
    }
}

TEST(DataFrameDescribeTest, ZeroRowNumericFrame) {
    const auto d = small_frame().head(0).describe();
    EXPECT_EQ(d.columns(), (Names{"statistic", "id", "score"}));
    EXPECT_EQ(column_of<double>(d, "id")[0], OptD{0.0});
    EXPECT_TRUE(column_of<double>(d, "id").is_null(1));
}

TEST(DataFrameDescribeTest, CategoricalWhenNoNumericColumns) {
    std::vector<AnyColumn> cols;
    cols.emplace_back(
        StrCol("s", std::vector<OptS>{"a"s, "b"s, "a"s, std::nullopt}));
    cols.emplace_back(BoolCol("b", std::vector{true, false, false, true}));
    const auto d = DataFrame(std::move(cols)).describe();
    EXPECT_EQ(d.columns(), (Names{"statistic", "s", "b"}));
    EXPECT_EQ(d.dtypes(),
              (std::vector{DType::String, DType::String, DType::String}));
    EXPECT_EQ(labels_of(d, "statistic"),
              (Names{"count", "unique", "top", "freq"}));
    EXPECT_EQ(labels_of(d, "s"), (Names{"3", "2", "a", "2"}));
    EXPECT_EQ(labels_of(d, "b"), (Names{"4", "2", "true", "2"}));
}

TEST(DataFrameDescribeTest, CategoricalAllNullColumn) {
    std::vector<AnyColumn> cols;
    cols.emplace_back(StrCol("s", std::vector<OptS>{std::nullopt}));
    const auto described = DataFrame(std::move(cols)).describe();
    const auto& s = column_of<std::string>(described, "s");
    EXPECT_EQ(s[0], OptS{"0"});
    EXPECT_EQ(s[1], OptS{"0"});
    EXPECT_TRUE(s.is_null(2));
    EXPECT_TRUE(s.is_null(3));
}

TEST(DataFrameDescribeTest, EmptyFrame) {
    EXPECT_EQ(DataFrame{}.describe().shape(), (Shape{0, 0}));
}

TEST(DataFrameDescribeTest, LabelColumnAvoidsNameClash) {
    std::vector<AnyColumn> cols;
    cols.emplace_back(IntCol("statistic", std::vector<std::int64_t>{1, 2}));
    cols.emplace_back(IntCol("_statistic", std::vector<std::int64_t>{3, 4}));
    const auto d = DataFrame(std::move(cols)).describe();
    EXPECT_EQ(d.columns(), (Names{"__statistic", "statistic", "_statistic"}));
    EXPECT_EQ(column_of<double>(d, "statistic")[1], OptD{1.5});
}

TEST(DataFrameDescribeTest, OriginalUnchanged) {
    const auto df = small_frame();
    (void)df.describe();
    EXPECT_EQ(df.shape(), (Shape{6, 3}));
}

TEST(DataFrameDescribeTest, AfterReadAndFilter) {
    const auto df = read_text("g,v\na,1\nb,2\na,3\na,NA\n");
    const auto d = df.filter(col("g").cmp_eq("a"s)).describe();
    const auto& v = column_of<double>(d, "v");
    EXPECT_EQ(v[0], OptD{2.0});
    EXPECT_EQ(v[1], OptD{2.0});
    EXPECT_EQ(v[3], OptD{1.0});
    EXPECT_EQ(v[7], OptD{3.0});
}

static DataFrame frame_of(std::vector<AnyColumn> cols) {
    return DataFrame(std::move(cols));
}

static std::string csv_of(const DataFrame& df,
                          const CSVReader::WriteOptions& opt = {}) {
    auto text = df.to_csv_string(opt);
    EXPECT_TRUE(text.has_value()) << (text ? "" : text.error().message);
    return text ? *text : std::string{};
}

static std::vector<std::string> lines_of(const std::string& text) {
    std::vector<std::string> out;
    std::size_t start = 0;
    while (true) {
        const auto end = text.find('\n', start);
        out.push_back(text.substr(start, end - start));
        if (end == std::string::npos) break;
        start = end + 1;
    }
    return out;
}

TEST(CellTextTest, FormatsEachType) {
    std::vector<AnyColumn> cols;
    cols.emplace_back(IntCol("i", std::vector<OptI>{-42, std::nullopt}));
    cols.emplace_back(DblCol("d", std::vector{3.0, 0.1}));
    cols.emplace_back(BoolCol("b", std::vector{true, false}));
    cols.emplace_back(StrCol("s", std::vector{"x y"s, ""s}));
    const auto df = frame_of(std::move(cols));
    EXPECT_EQ(CSVReader::cell_text(*df.column("i"), 0), OptS{"-42"});
    EXPECT_EQ(CSVReader::cell_text(*df.column("i"), 1), std::nullopt);
    EXPECT_EQ(CSVReader::cell_text(*df.column("d"), 0), OptS{"3.0"});
    EXPECT_EQ(CSVReader::cell_text(*df.column("d"), 1), OptS{"0.1"});
    EXPECT_EQ(CSVReader::cell_text(*df.column("b"), 1), OptS{"false"});
    EXPECT_EQ(CSVReader::cell_text(*df.column("s"), 1), OptS{""});
}

TEST(CellTextTest, DoubleFormatting) {
    using CSVReader::detail::format_double;
    EXPECT_EQ(format_double(3.0), "3.0");
    EXPECT_EQ(format_double(-0.0), "-0.0");
    EXPECT_EQ(format_double(0.1), "0.1");
    EXPECT_EQ(format_double(0.1 + 0.2), "0.30000000000000004");
    EXPECT_EQ(format_double(1e300), "1e+300");
    EXPECT_EQ(format_double(1e-300), "1e-300");
    EXPECT_EQ(format_double(123456789.0), "123456789.0");
    EXPECT_EQ(format_double(std::numeric_limits<double>::infinity()), "inf");
    EXPECT_EQ(format_double(-std::numeric_limits<double>::infinity()), "-inf");
    EXPECT_EQ(format_double(std::numeric_limits<double>::quiet_NaN()), "nan");
}

TEST(CellTextTest, DoubleTextReadsBackExactly) {
    std::mt19937_64 gen(5);
    std::uniform_real_distribution<double> dist(-1e6, 1e6);
    for (int i = 0; i < 2000; ++i) {
        const double v = dist(gen) * std::pow(10.0, i % 40 - 20);
        EXPECT_EQ(CSVReader::detail::parse_double(
                      CSVReader::detail::format_double(v)),
                  OptD{v});
    }
}

TEST(CellTextTest, DtypeNames) {
    EXPECT_EQ(CSVReader::dtype_name(DType::Bool), "bool");
    EXPECT_EQ(CSVReader::dtype_name(DType::Int64), "int64");
    EXPECT_EQ(CSVReader::dtype_name(DType::Double), "double");
    EXPECT_EQ(CSVReader::dtype_name(DType::String), "string");
    EXPECT_EQ(CSVReader::dtype_name(DType::Null), "null");
}

TEST(DisplayTest, SmallFrameExact) {
    const std::string expected =
        "   id  score  name\n"
        "0   1    1.5     a\n"
        "1   2     NA     b\n"
        "2   3    3.5     c\n"
        "3   4    4.5    NA\n"
        "4   5    5.5     e\n"
        "5   6    6.5     f";
    EXPECT_EQ(small_frame().to_string(), expected);
}

TEST(DisplayTest, StreamOperatorMatchesToString) {
    const auto df = small_frame();
    std::ostringstream os;
    os << df;
    EXPECT_EQ(os.str(), df.to_string());
}

TEST(DisplayTest, CustomNullText) {
    CSVReader::DisplayOptions opt;
    opt.null_text = "<null>";
    const auto out = small_frame().to_string(opt);
    EXPECT_NE(out.find("<null>"), std::string::npos);
    EXPECT_EQ(out.find("NA"), std::string::npos);
}

TEST(DisplayTest, BoolsDoublesAndEscapes) {
    std::vector<AnyColumn> cols;
    cols.emplace_back(BoolCol("ok", std::vector{true, false}));
    cols.emplace_back(DblCol("x", std::vector{3.0, -0.5}));
    cols.emplace_back(StrCol("s", std::vector{"a\nb"s, "t\tc\r"s}));
    const std::string expected =
        "      ok     x       s\n"
        "0   true   3.0    a\\nb\n"
        "1  false  -0.5  t\\tc\\r";
    EXPECT_EQ(frame_of(std::move(cols)).to_string(), expected);
}

TEST(DisplayTest, Utf8AlignsByCodePoints) {
    std::vector<AnyColumn> cols;
    cols.emplace_back(StrCol("w", std::vector{"caf\xC3\xA9"s, "abcde"s}));
    const auto lines = lines_of(frame_of(std::move(cols)).to_string());
    ASSERT_EQ(lines.size(), 3u);
    EXPECT_EQ(lines[1], "0   caf\xC3\xA9");
    EXPECT_EQ(lines[2], "1  abcde");
}

TEST(DisplayTest, LongCellsAreCut) {
    std::vector<AnyColumn> cols;
    cols.emplace_back(StrCol("s", std::vector{std::string(80, 'x')}));
    const auto lines = lines_of(frame_of(std::move(cols)).to_string());
    ASSERT_EQ(lines.size(), 2u);
    EXPECT_EQ(lines[1], "0  " + std::string(47, 'x') + "...");
}

TEST(DisplayTest, CuttingNeverSplitsACodePoint) {
    std::string s;
    for (int i = 0; i < 30; ++i) s += "\xC3\xA9";
    std::vector<AnyColumn> cols;
    cols.emplace_back(StrCol("s", std::vector{s}));
    CSVReader::DisplayOptions opt;
    opt.max_colwidth = 10;
    const auto lines = lines_of(frame_of(std::move(cols)).to_string(opt));
    std::string expected_cell;
    for (int i = 0; i < 7; ++i) expected_cell += "\xC3\xA9";
    EXPECT_EQ(lines[1], "0  " + expected_cell + "...");
}

TEST(DisplayTest, ColumnNamesAreCutToo) {
    std::vector<AnyColumn> cols;
    cols.emplace_back(
        IntCol(std::string(60, 'n'), std::vector<std::int64_t>{1}));
    CSVReader::DisplayOptions opt;
    opt.max_colwidth = 8;
    const auto lines = lines_of(frame_of(std::move(cols)).to_string(opt));
    EXPECT_EQ(lines[0], "   nnnnn...");
}

TEST(DisplayTest, NoColWidthLimit) {
    std::vector<AnyColumn> cols;
    cols.emplace_back(StrCol("s", std::vector{std::string(200, 'y')}));
    CSVReader::DisplayOptions opt;
    opt.max_colwidth = 0;
    EXPECT_NE(
        frame_of(std::move(cols)).to_string(opt).find(std::string(200, 'y')),
        std::string::npos);
}

static DataFrame counting_frame(const std::size_t rows,
                                const std::size_t cols) {
    std::vector<AnyColumn> out;
    for (std::size_t c = 0; c < cols; ++c) {
        std::vector<std::int64_t> v(rows);
        for (std::size_t r = 0; r < rows; ++r)
            v[r] = static_cast<std::int64_t>(r * 100 + c);
        out.emplace_back(IntCol(std::format("c{}", c), std::move(v)));
    }
    return DataFrame(std::move(out));
}

TEST(DisplayTest, RowsCutAboveSixty) {
    const auto lines = lines_of(counting_frame(61, 2).to_string());
    ASSERT_EQ(lines.size(), 1u + 5 + 1 + 5 + 2);
    EXPECT_EQ(lines[1].substr(0, 2), "0 ");
    EXPECT_EQ(lines[5].substr(0, 2), "4 ");
    EXPECT_EQ(lines[6].substr(0, 3), "...");
    EXPECT_EQ(lines[7].substr(0, 3), "56 ");
    EXPECT_EQ(lines[11].substr(0, 3), "60 ");
    EXPECT_EQ(lines[12], "");
    EXPECT_EQ(lines[13], "[61 rows x 2 columns]");
}

TEST(DisplayTest, ExactlySixtyRowsNotCut) {
    const auto lines = lines_of(counting_frame(60, 1).to_string());
    EXPECT_EQ(lines.size(), 61u);
    EXPECT_EQ(lines.back().substr(0, 3), "59 ");
}

TEST(DisplayTest, NoRowLimit) {
    CSVReader::DisplayOptions opt;
    opt.max_rows = 0;
    EXPECT_EQ(lines_of(counting_frame(500, 1).to_string(opt)).size(), 501u);
}

TEST(DisplayTest, OddTruncatedRowsPutsExtraAtTop) {
    CSVReader::DisplayOptions opt;
    opt.max_rows = 5;
    opt.truncated_rows = 3;
    const auto lines = lines_of(counting_frame(10, 1).to_string(opt));
    ASSERT_EQ(lines.size(), 1u + 2 + 1 + 1 + 2);
    EXPECT_EQ(lines[2].substr(0, 1), "1");
    EXPECT_EQ(lines[3].substr(0, 3), "...");
    EXPECT_EQ(lines[4].substr(0, 1), "9");
}

TEST(DisplayTest, TruncatedRowsLargerThanFrameShowsAll) {
    CSVReader::DisplayOptions opt;
    opt.max_rows = 2;
    opt.truncated_rows = 10;
    const auto out = counting_frame(4, 1).to_string(opt);
    EXPECT_EQ(lines_of(out).size(), 5u);
    EXPECT_EQ(out.find("..."), std::string::npos);
}

TEST(DisplayTest, ColumnsCutAboveTwenty) {
    const auto lines = lines_of(counting_frame(2, 25).to_string());
    ASSERT_EQ(lines.size(), 5u);
    EXPECT_NE(lines[0].find("c9"), std::string::npos);
    EXPECT_EQ(lines[0].find("c10 "), std::string::npos);
    EXPECT_NE(lines[0].find("..."), std::string::npos);
    EXPECT_NE(lines[0].find("c15"), std::string::npos);
    EXPECT_NE(lines[0].find("c24"), std::string::npos);
    EXPECT_EQ(lines[0].find("c14"), std::string::npos);
    EXPECT_EQ(lines[4], "[2 rows x 25 columns]");
}

TEST(DisplayTest, RowsAndColumnsCutTogether) {
    const auto lines = lines_of(counting_frame(100, 30).to_string());
    EXPECT_EQ(lines.back(), "[100 rows x 30 columns]");
    EXPECT_NE(lines[6].find("..."), std::string::npos);
}

TEST(DisplayTest, AllTableLinesHaveEqualWidth) {
    const auto lines = lines_of(counting_frame(100, 30).to_string());
    for (std::size_t i = 1; i < lines.size() - 2; ++i) {
        EXPECT_EQ(lines[i].size(), lines[0].size()) << "line " << i;
    }
}

TEST(DisplayTest, IndexWidthGrowsWithRowCount) {
    CSVReader::DisplayOptions opt;
    opt.max_rows = 0;
    const auto lines = lines_of(counting_frame(12, 1).to_string(opt));
    EXPECT_EQ(lines[1].substr(0, 3), "0  ");
    EXPECT_EQ(lines[12].substr(0, 3), "11 ");
}

TEST(DisplayTest, EmptyFrames) {
    EXPECT_EQ(DataFrame{}.to_string(), "Empty DataFrame");
    EXPECT_EQ(small_frame().head(0).to_string(),
              "Empty DataFrame\nColumns: [id, score, name]");
}

TEST(DisplayTest, AllNullColumn) {
    std::vector<AnyColumn> cols;
    cols.emplace_back(
        DblCol("x", std::vector<OptD>{std::nullopt, std::nullopt}));
    EXPECT_EQ(frame_of(std::move(cols)).to_string(), "    x\n0  NA\n1  NA");
}

TEST(DisplayTest, DescribeIsDisplayable) {
    const auto lines = lines_of(small_frame().describe().to_string());
    ASSERT_EQ(lines.size(), 9u);
    EXPECT_NE(lines[1].find("count"), std::string::npos);
    EXPECT_NE(lines[1].find("6.0"), std::string::npos);
}

TEST(InfoTest, SmallFrameExact) {
    const auto mem = 6 * (sizeof(std::int64_t) + 1) + 6 * (sizeof(double) + 1) +
                     6 * (sizeof(std::string) + 1) + 5;
    const std::string expected =
        "CSVReader::DataFrame\n"
        "Rows: 6, Columns: 3\n"
        "#  Column  Non-Null Count  Dtype\n"
        "-  ------  --------------  ------\n"
        "0  id      6 non-null      int64\n"
        "1  score   5 non-null      double\n"
        "2  name    5 non-null      string\n"
        "dtypes: double(1), int64(1), string(1)\n"
        "memory usage: " +
        std::to_string(mem) + " bytes";
    EXPECT_EQ(small_frame().info(), expected);
    EXPECT_EQ(small_frame().memory_usage(), mem);
}

TEST(InfoTest, EmptyFrame) {
    const std::string expected =
        "CSVReader::DataFrame\n"
        "Rows: 0, Columns: 0\n"
        "#  Column  Non-Null Count  Dtype\n"
        "-  ------  --------------  -----\n"
        "dtypes: none\n"
        "memory usage: 0 bytes";
    EXPECT_EQ(DataFrame{}.info(), expected);
}

TEST(InfoTest, ManyColumnsRightAlignNumbers) {
    const auto lines = lines_of(counting_frame(1, 12).info());
    EXPECT_EQ(lines[2].substr(0, 3), " # ");
    EXPECT_EQ(lines[4].substr(0, 3), " 0 ");
    EXPECT_EQ(lines[15].substr(0, 3), "11 ");
    EXPECT_EQ(lines[16], "dtypes: int64(12)");
}

TEST(InfoTest, BoolDtypeAndNullCounts) {
    std::vector<AnyColumn> cols;
    cols.emplace_back(BoolCol("b", std::vector<std::optional<bool>>{
                                       true, std::nullopt, std::nullopt}));
    const auto out = frame_of(std::move(cols)).info();
    EXPECT_NE(out.find("1 non-null"), std::string::npos);
    EXPECT_NE(out.find("dtypes: bool(1)"), std::string::npos);
}

TEST(InfoTest, MemoryUsageUnits) {
    using CSVReader::detail::human_bytes;
    EXPECT_EQ(human_bytes(0), "0 bytes");
    EXPECT_EQ(human_bytes(1023), "1023 bytes");
    EXPECT_EQ(human_bytes(1024), "1.0 KB");
    EXPECT_EQ(human_bytes(1536), "1.5 KB");
    EXPECT_EQ(human_bytes(1024 * 1024), "1.0 MB");
    EXPECT_EQ(human_bytes(std::size_t{5} * 1024 * 1024 * 1024), "5.0 GB");
}

TEST(InfoTest, MemoryGrowsWithStrings) {
    std::vector<AnyColumn> a;
    a.emplace_back(StrCol("s", std::vector{"x"s}));
    std::vector<AnyColumn> b;
    b.emplace_back(StrCol("s", std::vector{std::string(1000, 'x')}));
    EXPECT_EQ(frame_of(std::move(b)).memory_usage() -
                  frame_of(std::move(a)).memory_usage(),
              999u);
}

TEST(ToCsvTest, SmallFrameExact) {
    EXPECT_EQ(
        csv_of(small_frame()),
        "id,score,name\n1,1.5,a\n2,,b\n3,3.5,c\n4,4.5,\n5,5.5,e\n6,6.5,f\n");
}

TEST(ToCsvTest, QuotesOnlyWhenNeeded) {
    std::vector<AnyColumn> cols;
    cols.emplace_back(
        StrCol("s", std::vector{"plain"s, "a,b"s, "say \"hi\""s, "two\nlines"s,
                                "cr\rhere"s, "  spaced  "s, "semi;colon"s}));
    EXPECT_EQ(csv_of(frame_of(std::move(cols))),
              "s\nplain\n\"a,b\"\n\"say \"\"hi\"\"\"\n\"two\nlines\"\n"
              "\"cr\rhere\"\n  spaced  \nsemi;colon\n");
}

TEST(ToCsvTest, HeaderNamesAreQuotedToo) {
    std::vector<AnyColumn> cols;
    cols.emplace_back(IntCol("a,b", std::vector<std::int64_t>{1}));
    cols.emplace_back(IntCol("c\"d", std::vector<std::int64_t>{2}));
    EXPECT_EQ(csv_of(frame_of(std::move(cols))), "\"a,b\",\"c\"\"d\"\n1,2\n");
}

TEST(ToCsvTest, NoHeader) {
    CSVReader::WriteOptions opt;
    opt.header = false;
    EXPECT_EQ(csv_of(small_frame().head(2), opt), "1,1.5,a\n2,,b\n");
}

TEST(ToCsvTest, NullText) {
    CSVReader::WriteOptions opt;
    opt.null_text = "NA";
    EXPECT_EQ(csv_of(small_frame().head(2), opt),
              "id,score,name\n1,1.5,a\n2,NA,b\n");
}

TEST(ToCsvTest, NullTextIsQuotedWhenNeeded) {
    CSVReader::WriteOptions opt;
    opt.null_text = "n,a";
    EXPECT_EQ(csv_of(small_frame().head(2).tail(1), opt),
              "id,score,name\n2,\"n,a\",b\n");
}

TEST(ToCsvTest, OtherDelimiters) {
    CSVReader::WriteOptions opt;
    opt.delimiter = ';';
    std::vector<AnyColumn> cols;
    cols.emplace_back(StrCol("a", std::vector{"x,y"s, "p;q"s}));
    cols.emplace_back(DblCol("b", std::vector{1.0, 2.5}));
    EXPECT_EQ(csv_of(frame_of(std::move(cols)), opt),
              "a;b\nx,y;1.0\n\"p;q\";2.5\n");
}

TEST(ToCsvTest, TabDelimiterQuotesTabs) {
    CSVReader::WriteOptions opt;
    opt.delimiter = '\t';
    std::vector<AnyColumn> cols;
    cols.emplace_back(StrCol("a", std::vector{"x\ty"s}));
    cols.emplace_back(StrCol("b", std::vector{"z"s}));
    EXPECT_EQ(csv_of(frame_of(std::move(cols)), opt), "a\tb\n\"x\ty\"\tz\n");
}

TEST(ToCsvTest, LineTerminators) {
    for (const std::string term : {"\n", "\r\n", "\r"}) {
        CSVReader::WriteOptions opt;
        opt.line_terminator = term;
        EXPECT_EQ(csv_of(small_frame().head(1), opt),
                  "id,score,name" + term + "1,1.5,a" + term);
    }
}

TEST(ToCsvTest, InvalidOptions) {
    for (const char d : {'"', '\n', '\r'}) {
        CSVReader::WriteOptions opt;
        opt.delimiter = d;
        const auto r = small_frame().to_csv_string(opt);
        ASSERT_FALSE(r.has_value());
        EXPECT_EQ(r.error().kind, Error::Kind::InvalidArgument);
    }
    for (const std::string term : {"", "\n\n", ";", "\n\r"}) {
        CSVReader::WriteOptions opt;
        opt.line_terminator = term;
        EXPECT_FALSE(small_frame().to_csv_string(opt).has_value());
    }
}

TEST(ToCsvTest, SingleColumnNullsAreQuotedSoLinesAreNotBlank) {
    std::vector<AnyColumn> cols;
    cols.emplace_back(IntCol("x", std::vector<OptI>{1, std::nullopt, 3}));
    const auto text = csv_of(frame_of(std::move(cols)));
    EXPECT_EQ(text, "x\n1\n\"\"\n3\n");
    const auto back = read_text(text);
    ASSERT_EQ(back.num_rows(), 3u);
    EXPECT_TRUE(column_of<std::int64_t>(back, "x").is_null(1));
}

TEST(ToCsvTest, DoublesKeepTheirType) {
    std::vector<AnyColumn> cols;
    cols.emplace_back(DblCol("x", std::vector{1.0, 2.0, -3.0}));
    const auto text = csv_of(frame_of(std::move(cols)));
    EXPECT_EQ(text, "x\n1.0\n2.0\n-3.0\n");
    EXPECT_EQ(read_text(text).dtypes(), (std::vector{DType::Double}));
}

TEST(ToCsvTest, ZeroRowsWritesHeaderOnly) {
    EXPECT_EQ(csv_of(small_frame().head(0)), "id,score,name\n");
    CSVReader::WriteOptions opt;
    opt.header = false;
    EXPECT_EQ(csv_of(small_frame().head(0), opt), "");
}

TEST(ToCsvTest, NoColumnsWritesNothing) { EXPECT_EQ(csv_of(DataFrame{}), ""); }

TEST(ToCsvTest, WritesFileThatReadsBack) {
    const TempCsv f("");
    const auto df = small_frame();
    const auto written = df.to_csv(f.path());
    ASSERT_TRUE(written.has_value()) << written.error().message;
    const auto back = read_ok(f.path());
    EXPECT_EQ(back.columns(), df.columns());
    EXPECT_EQ(back.dtypes(), df.dtypes());
    EXPECT_EQ(column_of<double>(back, "score")[2], OptD{3.5});
    EXPECT_TRUE(column_of<double>(back, "score").is_null(1));
    EXPECT_TRUE(column_of<std::string>(back, "name").is_null(3));
}

TEST(ToCsvTest, OverwritesExistingFile) {
    const TempCsv f("old content that is much longer than the new one\n");
    ASSERT_TRUE(small_frame().head(1).to_csv(f.path()).has_value());
    std::ifstream in(f.path(), std::ios::binary);
    const std::string content((std::istreambuf_iterator<char>(in)), {});
    EXPECT_EQ(content, "id,score,name\n1,1.5,a\n");
}

TEST(ToCsvTest, UnwritablePathIsError) {
    const auto r = small_frame().to_csv("/definitely/not/a/dir/out.csv");
    ASSERT_FALSE(r.has_value());
    EXPECT_EQ(r.error().kind, Error::Kind::WriteFailed);
}

TEST(ToCsvTest, InvalidOptionsDoNotTouchTheFile) {
    const TempCsv f("keep me\n");
    CSVReader::WriteOptions opt;
    opt.delimiter = '"';
    EXPECT_FALSE(small_frame().to_csv(f.path(), opt).has_value());
    std::ifstream in(f.path(), std::ios::binary);
    const std::string content((std::istreambuf_iterator<char>(in)), {});
    EXPECT_EQ(content, "keep me\n");
}

TEST(ToCsvTest, NonFiniteDoublesAreWrittenAsText) {
    std::vector<AnyColumn> cols;
    cols.emplace_back(
        DblCol("x", std::vector{std::numeric_limits<double>::infinity(),
                                std::numeric_limits<double>::quiet_NaN()}));
    EXPECT_EQ(csv_of(frame_of(std::move(cols))), "x\ninf\nnan\n");
}

TEST(RoundTripTest, SmallFrame) {
    const auto df = small_frame();
    const auto back = read_text(csv_of(df));
    EXPECT_EQ(back.dtypes(), df.dtypes());
    EXPECT_EQ(csv_of(back), csv_of(df));
}

TEST(RoundTripTest, StringsThatLookLikeOtherTypesNeedOverrides) {
    std::vector<AnyColumn> cols;
    cols.emplace_back(StrCol("s", std::vector{"123"s, "007"s}));
    const auto df = frame_of(std::move(cols));
    const auto text = csv_of(df);
    EXPECT_EQ(read_text(text).dtypes(), (std::vector{DType::Int64}));
    ReadOptions opt;
    opt.dtypes = {{"s", DType::String}};
    const auto back = read_text(text, opt);
    EXPECT_EQ(column_of<std::string>(back, "s")[1], OptS{"007"});
}

TEST(RoundTripTest, StringsEqualToNullTokensComeBackNull) {
    std::vector<AnyColumn> cols;
    cols.emplace_back(StrCol("s", std::vector{"NA"s, ""s, "ok"s}));
    const auto back = read_text(csv_of(frame_of(std::move(cols))));
    EXPECT_EQ(column_of<std::string>(back, "s").null_count(), 2u);
}

TEST(RoundTripTest, EveryOptionCombination) {
    const auto df = small_frame();
    for (const char d : {',', ';', '\t', '|'}) {
        for (const std::string term : {"\n", "\r\n", "\r"}) {
            for (const std::string null_text : {"", "NA", "null"}) {
                CSVReader::WriteOptions w;
                w.delimiter = d;
                w.line_terminator = term;
                w.null_text = null_text;
                ReadOptions r;
                r.delimiter = d;
                const auto back = read_text(csv_of(df, w), r);
                EXPECT_EQ(csv_of(back), csv_of(df))
                    << int(d) << " " << term.size() << " " << null_text;
            }
        }
    }
}

TEST(RoundTripTest, WithoutHeader) {
    CSVReader::WriteOptions w;
    w.header = false;
    ReadOptions r;
    r.has_header = false;
    const auto back = read_text(csv_of(small_frame(), w), r);
    EXPECT_EQ(back.columns(), (Names{"0", "1", "2"}));
    EXPECT_EQ(back.dtypes(), small_frame().dtypes());
}

TEST(DisplayTest, TrailingSpacesInValuesAreKept) {
    std::vector<AnyColumn> cols;
    cols.emplace_back(StrCol("s", std::vector{"x  "s, "  y"s}));
    EXPECT_EQ(frame_of(std::move(cols)).to_string(), "     s\n0  x  \n1    y");
}

template <typename D>
concept GetOnConstRvalue =
    requires { std::declval<const D&&>().template get<double>("x"); };

template <typename D>
concept ColumnOnConstRvalue =
    requires { std::declval<const D&&>().column("x"); };

TEST(DataFrameTemporaryTest, GetOnLvalueReturnsPointer) {
    static_assert(std::is_same_v<
                  decltype(std::declval<const DataFrame&>().get<double>("x")),
                  const DblCol*>);
    static_assert(
        std::is_same_v<decltype(std::declval<const DataFrame&>().column("x")),
                       const AnyColumn*>);
    static_assert(
        std::is_same_v<decltype(std::declval<const DataFrame&>().columns()),
                       const Names&>);
}

TEST(DataFrameTemporaryTest, GetOnTemporaryReturnsOwningOptional) {
    static_assert(std::is_same_v<decltype(DataFrame{}.get<double>("x")),
                                 std::optional<DblCol>>);
    static_assert(std::is_same_v<decltype(DataFrame{}.column("x")),
                                 std::optional<AnyColumn>>);
    static_assert(std::is_same_v<decltype(DataFrame{}.columns()),
                                 std::vector<std::string>>);
}

TEST(DataFrameTemporaryTest, StoringAPointerFromATemporaryDoesNotCompile) {
    static_assert(!std::is_convertible_v<decltype(DataFrame{}.get<double>("x")),
                                         const DblCol*>);
    static_assert(!std::is_convertible_v<decltype(DataFrame{}.column("x")),
                                         const AnyColumn*>);
}

TEST(DataFrameTemporaryTest, ConstRvalueAccessIsDeleted) {
    static_assert(!GetOnConstRvalue<DataFrame>);
    static_assert(!ColumnOnConstRvalue<DataFrame>);
}

TEST(DataFrameTemporaryTest, DescribeResultCanBeKept) {
    const auto id = small_frame().describe().get<double>("id");
    ASSERT_TRUE(id.has_value());
    EXPECT_EQ((*id)[0], OptD{6.0});
    EXPECT_EQ((*id)[1], OptD{3.5});
    EXPECT_EQ(id->name(), "id");
}

TEST(DataFrameTemporaryTest, OneLinersStillWork) {
    EXPECT_EQ(small_frame().get<std::int64_t>("id")->sum(), 21);
    EXPECT_EQ(read_text("x\n1\n2\n").get<std::int64_t>("x")->max(), OptI{2});
    EXPECT_EQ(small_frame().head(2).columns(), (Names{"id", "score", "name"}));
    EXPECT_EQ(CSVReader::dtype_of(*small_frame().column("score")),
              DType::Double);
    const auto read_back = CSVReader::read(dataFile("test_basic.csv"));
    ASSERT_TRUE(read_back.has_value());
    EXPECT_EQ(CSVReader::read(dataFile("test_basic.csv"))
                  ->get<double>("score")
                  ->size(),
              3u);
}

TEST(DataFrameTemporaryTest, MissingOrWrongTypeOnTemporaryIsNullopt) {
    EXPECT_FALSE(small_frame().get<std::int64_t>("nope").has_value());
    EXPECT_FALSE(small_frame().get<double>("id").has_value());
    EXPECT_FALSE(small_frame().column("nope").has_value());
}

TEST(DataFrameTemporaryTest, ColumnMovedOutKeepsNulls) {
    const auto score = small_frame().get<double>("score");
    ASSERT_TRUE(score.has_value());
    EXPECT_EQ(score->size(), 6u);
    EXPECT_TRUE(score->is_null(1));
    EXPECT_EQ(score->null_count(), 1u);
}

TEST(DataFrameTemporaryTest, MovedOutColumnCanBuildANewFrame) {
    auto id = small_frame().column("id");
    ASSERT_TRUE(id.has_value());
    std::vector<AnyColumn> cols;
    cols.push_back(std::move(*id));
    const DataFrame df(std::move(cols));
    EXPECT_EQ(df.shape(), (Shape{6, 1}));
}

static ::testing::AssertionResult fast_filter_matches_rows(
    const DataFrame& df, const CSVReader::RowPredicate& predicate) {
    if (!predicate.is_structured())
        return ::testing::AssertionFailure() << "predicate is not structured";
    const auto fast = df.filter(predicate);
    const auto slow = df.filter(
        [predicate](const CSVReader::RowView& rv) { return predicate(rv); });
    if (fast.shape() != slow.shape())
        return ::testing::AssertionFailure()
               << "fast kept " << fast.num_rows() << " rows, row path kept "
               << slow.num_rows();
    if (csv_of(fast) != csv_of(slow))
        return ::testing::AssertionFailure() << "kept different rows";
    return ::testing::AssertionSuccess();
}

static DataFrame tricky_frame() {
    constexpr auto hi = std::numeric_limits<std::int64_t>::max();
    constexpr auto lo = std::numeric_limits<std::int64_t>::min();
    constexpr auto inf = std::numeric_limits<double>::infinity();
    constexpr auto nan = std::numeric_limits<double>::quiet_NaN();
    std::vector<AnyColumn> cols;
    cols.emplace_back(IntCol(
        "i", std::vector<OptI>{0, -1, 1, 127, 128, 255, 256, -128, -129, 65535,
                               65536, hi, lo, 42, std::nullopt, 7}));
    cols.emplace_back(DblCol(
        "d",
        std::vector<OptD>{0.0, -0.0, 0.5, 1.0, -2.0, 1e300, -1e-300, inf, -inf,
                          nan, 0.1, 3.0, std::nullopt, 42.0, 1e20, 7.25}));
    cols.emplace_back(
        BoolCol("b", std::vector<OptB>{true, false, true, std::nullopt, false,
                                       true, false, true, false, true, false,
                                       true, false, true, false, true}));
    cols.emplace_back(StrCol(
        "s",
        std::vector<OptS>{"0"s, "-1"s, " 1"s, "abc"s, ""s, "128"s, "1.5"s,
                          "true"s, "42"s, "9223372036854775808"s, std::nullopt,
                          "7"s, "1e3"s, "-0"s, "x y"s, "inf"s}));
    return DataFrame(std::move(cols));
}

template <typename V>
static void expect_all_ops_match(const DataFrame& df, const std::string& name,
                                 const V& value) {
    EXPECT_TRUE(fast_filter_matches_rows(df, col(name).cmp_eq(value))) << name;
    EXPECT_TRUE(fast_filter_matches_rows(df, col(name).cmp_ne(value))) << name;
    EXPECT_TRUE(fast_filter_matches_rows(df, col(name).cmp_lt(value))) << name;
    EXPECT_TRUE(fast_filter_matches_rows(df, col(name).cmp_le(value))) << name;
    EXPECT_TRUE(fast_filter_matches_rows(df, col(name).cmp_gt(value))) << name;
    EXPECT_TRUE(fast_filter_matches_rows(df, col(name).cmp_ge(value))) << name;
}

TEST(FastFilterTest, EveryValueTypeOnEveryColumnType) {
    const auto df = tricky_frame();
    for (const std::string name : {"i", "d", "b", "s", "missing"}) {
        expect_all_ops_match(df, name, 0);
        expect_all_ops_match(df, name, 7);
        expect_all_ops_match(df, name, -1);
        expect_all_ops_match(df, name, 42LL);
        expect_all_ops_match(df, name,
                             std::numeric_limits<std::int64_t>::max());
        expect_all_ops_match(df, name, 128u);
        expect_all_ops_match(df, name, std::uint64_t{65535});
        expect_all_ops_match(df, name, static_cast<short>(-128));
        expect_all_ops_match(df, name, static_cast<unsigned short>(255));
        expect_all_ops_match(df, name, static_cast<signed char>(127));
        expect_all_ops_match(df, name, static_cast<unsigned char>(42));
        expect_all_ops_match(df, name, 'A');
        expect_all_ops_match(df, name, 0.5);
        expect_all_ops_match(df, name, -0.0);
        expect_all_ops_match(df, name, 7.25);
        expect_all_ops_match(df, name, 0.1);
        expect_all_ops_match(df, name, std::numeric_limits<double>::infinity());
        expect_all_ops_match(df, name,
                             std::numeric_limits<double>::quiet_NaN());
        expect_all_ops_match(df, name, 0.1f);
        expect_all_ops_match(df, name, 7.25f);
        expect_all_ops_match(df, name, "abc"s);
        expect_all_ops_match(df, name, ""s);
        expect_all_ops_match(df, name, "true"s);
        expect_all_ops_match(df, name, "7"s);
        expect_all_ops_match(df, name, "0.1"s);
        expect_all_ops_match(df, name, "3.0"s);
        expect_all_ops_match(df, name, "-0.0"s);
    }
}

TEST(FastFilterTest, IndexSelectors) {
    const auto df = tricky_frame();
    for (std::size_t i = 0; i < 6; ++i) {
        expect_all_ops_match(df, std::to_string(i), 7);
        EXPECT_TRUE(fast_filter_matches_rows(df, col_idx(i).cmp_eq(7)));
        EXPECT_TRUE(fast_filter_matches_rows(df, col_idx(i).cmp_gt(0.5)));
        EXPECT_TRUE(fast_filter_matches_rows(df, col_idx(i).cmp_ne("true"s)));
    }
}

TEST(FastFilterTest, CombinedPredicates) {
    const auto df = tricky_frame();
    EXPECT_TRUE(fast_filter_matches_rows(
        df, (col("i").cmp_gt(0) && col("d").cmp_lt(100.0)) ||
                !col("b").cmp_eq("true"s)));
    EXPECT_TRUE(fast_filter_matches_rows(
        df, !(col("s").cmp_eq("abc"s) || col("i").cmp_le(-1)) &&
                col("d").cmp_ne(0.0)));
    EXPECT_TRUE(fast_filter_matches_rows(df, !!col("i").cmp_eq(7)));
    EXPECT_TRUE(fast_filter_matches_rows(
        df, col("missing").cmp_eq(1) || col("i").cmp_eq(7)));
    EXPECT_TRUE(fast_filter_matches_rows(df, !col("missing").cmp_eq(1)));
}

TEST(FastFilterTest, DeepTrees) {
    const auto df = tricky_frame();
    auto p = col("i").cmp_eq(0);
    for (int i = 1; i < 300; ++i) p = std::move(p) || col("i").cmp_eq(i);
    EXPECT_TRUE(fast_filter_matches_rows(df, p));
    EXPECT_TRUE(fast_filter_matches_rows(df, !p && col("d").cmp_gt(0.0)));
}

TEST(FastFilterTest, KeepsAllColumnsAndNulls) {
    const auto df = tricky_frame();
    const auto kept = df.filter(col("i").cmp_ge(0));
    EXPECT_EQ(kept.columns(), df.columns());
    EXPECT_EQ(kept.dtypes(), df.dtypes());
    EXPECT_TRUE(fast_filter_matches_rows(df, col("i").cmp_ge(0)));
}

TEST(FastFilterTest, EmptyPredicateOnEmptyFrameIsFine) {
    EXPECT_EQ(DataFrame{}.filter(CSVReader::RowPredicate{}).shape(),
              (Shape{0, 0}));
    EXPECT_EQ(
        small_frame().head(0).filter(CSVReader::RowPredicate{}).num_rows(), 0u);
}

TEST(FastFilterTest, EmptyPredicateOnRowsThrows) {
    EXPECT_THROW((void)small_frame().filter(CSVReader::RowPredicate{}),
                 std::bad_function_call);
}

TEST(FastFilterTest, LambdaPredicatesStillSeeRows) {
    const auto df = small_frame();
    int calls = 0;
    const auto kept = df.filter([&calls](const CSVReader::RowView& rv) {
        ++calls;
        return rv.get<int>(0).value_or(0) % 2 == 0;
    });
    EXPECT_EQ(calls, 6);
    EXPECT_EQ(kept.num_rows(), 3u);
}

TEST(FastFilterTest, ReadThenFilter) {
    const auto df = read_text("id,price,sym\n1,1.5,A\n2,,B\n3,2.0,A\n4,9,C\n");
    EXPECT_TRUE(fast_filter_matches_rows(
        df, col("price").cmp_gt(1.0) && col("sym").cmp_eq("A"s)));
    EXPECT_EQ(df.filter(col("price").cmp_gt(1.0) && col("sym").cmp_eq("A"s))
                  .num_rows(),
              2u);
    EXPECT_EQ(df.filter(col("price").cmp_eq(9)).num_rows(), 0u);
    EXPECT_EQ(df.filter(col("price").cmp_eq(9.0)).num_rows(), 1u);
}
