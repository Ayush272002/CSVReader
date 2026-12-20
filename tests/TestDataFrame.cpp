#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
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
    for (const std::size_t r : {1u, 3u, 4u, 5u, 6u, 7u})
        EXPECT_EQ(x[r], OptD{7.0}) << r;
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
