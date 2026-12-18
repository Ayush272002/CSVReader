#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "csvreader/utils.hpp"

using namespace std::string_view_literals;
using CSVReader::DType;
using namespace CSVReader::detail;

TEST(UtilsTrimTest, RemovesSurroundingWhitespace) {
    EXPECT_EQ(trim("  abc  "), "abc");
    EXPECT_EQ(trim("\t\r\n abc \v\f"), "abc");
    EXPECT_EQ(trim("abc"), "abc");
}

TEST(UtilsTrimTest, KeepsInnerWhitespace) {
    EXPECT_EQ(trim("  a b  c "), "a b  c");
}

TEST(UtilsTrimTest, EmptyAndAllWhitespace) {
    EXPECT_EQ(trim(""), "");
    EXPECT_EQ(trim("   \t\r\n"), "");
}

TEST(UtilsTrimTest, LeftAndRightOnly) {
    EXPECT_EQ(ltrim("  abc  "), "abc  ");
    EXPECT_EQ(rtrim("  abc  "), "  abc");
}

TEST(UtilsTrimTest, ReturnsViewIntoInput) {
    constexpr std::string_view s = "  abc  ";
    const auto t = trim(s);
    EXPECT_EQ(t.data(), s.data() + 2);
}

TEST(UtilsTrimTest, UsableAtCompileTime) {
    static_assert(trim("  x ") == "x");
    static_assert(ltrim(" x ") == "x ");
    static_assert(rtrim(" x ") == " x");
    static_assert(trim("").empty());
}

TEST(UtilsNullTest, DefaultTokens) {
    for (const auto tok :
         {""sv, "NA"sv, "N/A"sv, "NaN"sv, "nan"sv, "null"sv, "NULL"sv}) {
        EXPECT_TRUE(is_null_token(tok)) << "token: '" << tok << "'";
    }
}

TEST(UtilsNullTest, MatchesAfterTrimming) {
    EXPECT_TRUE(is_null_token("  NA "));
    EXPECT_TRUE(is_null_token("   "));
    EXPECT_TRUE(is_null_token("\tnull\r"));
}

TEST(UtilsNullTest, NonNullValues) {
    EXPECT_FALSE(is_null_token("0"));
    EXPECT_FALSE(is_null_token("abc"));
    EXPECT_FALSE(is_null_token("false"));
    EXPECT_FALSE(is_null_token("NAN_VALUE"));
    EXPECT_FALSE(is_null_token("N A"));
}

TEST(UtilsNullTest, CaseSensitive) {
    EXPECT_FALSE(is_null_token("Null"));
    EXPECT_FALSE(is_null_token("na"));
}

TEST(UtilsNullTest, CustomTokens) {
    constexpr std::array tokens{"-"sv, "missing"sv};
    EXPECT_TRUE(is_null_token("-", tokens));
    EXPECT_TRUE(is_null_token(" missing ", tokens));
    EXPECT_FALSE(is_null_token("NA", tokens));
}

TEST(UtilsNullTest, EmptyNotNullWithoutEmptyToken) {
    constexpr std::array tokens{"NA"sv};
    EXPECT_FALSE(is_null_token("", tokens));
    EXPECT_FALSE(is_null_token("  ", tokens));
}

TEST(UtilsNullTest, NoTokensMeansNothingIsNull) {
    const std::span<const std::string_view> none{};
    EXPECT_FALSE(is_null_token("", none));
    EXPECT_FALSE(is_null_token("NA", none));
}

TEST(UtilsParseBoolTest, AcceptedSpellings) {
    for (const auto s : {"true"sv, "True"sv, "TRUE"sv}) {
        EXPECT_EQ(parse_bool(s), std::optional{true}) << s;
    }
    for (const auto s : {"false"sv, "False"sv, "FALSE"sv}) {
        EXPECT_EQ(parse_bool(s), std::optional{false}) << s;
    }
}

TEST(UtilsParseBoolTest, Trims) {
    EXPECT_EQ(parse_bool("  true "), std::optional{true});
}

TEST(UtilsParseBoolTest, Rejects) {
    for (const auto s : {""sv, "0"sv, "1"sv, "yes"sv, "no"sv, "tRuE"sv, "t"sv,
                         "truee"sv, "true1"sv}) {
        EXPECT_FALSE(parse_bool(s).has_value()) << s;
    }
}

TEST(UtilsParseIntTest, Basic) {
    EXPECT_EQ(parse_int64("0"), std::optional<std::int64_t>{0});
    EXPECT_EQ(parse_int64("42"), std::optional<std::int64_t>{42});
    EXPECT_EQ(parse_int64("-17"), std::optional<std::int64_t>{-17});
    EXPECT_EQ(parse_int64("+5"), std::optional<std::int64_t>{5});
    EXPECT_EQ(parse_int64("007"), std::optional<std::int64_t>{7});
}

TEST(UtilsParseIntTest, Trims) {
    EXPECT_EQ(parse_int64("  13300000 "),
              std::optional<std::int64_t>{13300000});
}

TEST(UtilsParseIntTest, Limits) {
    constexpr auto max = std::numeric_limits<std::int64_t>::max();
    constexpr auto min = std::numeric_limits<std::int64_t>::min();
    EXPECT_EQ(parse_int64("9223372036854775807"), std::optional{max});
    EXPECT_EQ(parse_int64("-9223372036854775808"), std::optional{min});
}

TEST(UtilsParseIntTest, Overflow) {
    EXPECT_FALSE(parse_int64("9223372036854775808").has_value());
    EXPECT_FALSE(parse_int64("-9223372036854775809").has_value());
}

TEST(UtilsParseIntTest, Rejects) {
    for (const auto s :
         {""sv, " "sv, "+"sv, "-"sv, "+-1"sv, "--1"sv, "++1"sv, "1.0"sv,
          "1e3"sv, "12abc"sv, "abc"sv, "1 2"sv, "0x10"sv, "true"sv}) {
        EXPECT_FALSE(parse_int64(s).has_value()) << "'" << s << "'";
    }
}

TEST(UtilsParseDoubleTest, Basic) {
    EXPECT_EQ(parse_double("3.5"), std::optional{3.5});
    EXPECT_EQ(parse_double("-0.25"), std::optional{-0.25});
    EXPECT_EQ(parse_double("+2.5"), std::optional{2.5});
    EXPECT_EQ(parse_double("10"), std::optional{10.0});
}

TEST(UtilsParseDoubleTest, LeadingAndTrailingDot) {
    EXPECT_EQ(parse_double(".5"), std::optional{0.5});
    EXPECT_EQ(parse_double("-.5"), std::optional{-0.5});
    EXPECT_EQ(parse_double("5."), std::optional{5.0});
}

TEST(UtilsParseDoubleTest, Scientific) {
    EXPECT_EQ(parse_double("1e3"), std::optional{1000.0});
    EXPECT_EQ(parse_double("1.5E-2"), std::optional{0.015});
    EXPECT_EQ(parse_double("-2e+2"), std::optional{-200.0});
}

TEST(UtilsParseDoubleTest, Trims) {
    EXPECT_EQ(parse_double("  1.25\t"), std::optional{1.25});
}

TEST(UtilsParseDoubleTest, RejectsNanAndInf) {
    for (const auto s : {"nan"sv, "NaN"sv, "-nan"sv, "inf"sv, "-inf"sv,
                         "infinity"sv, "INF"sv}) {
        EXPECT_FALSE(parse_double(s).has_value()) << s;
    }
}

TEST(UtilsParseDoubleTest, RejectsOutOfRange) {
    EXPECT_FALSE(parse_double("1e400").has_value());
}

TEST(UtilsParseDoubleTest, Rejects) {
    for (const auto s :
         {""sv, " "sv, "."sv, "-"sv, "+"sv, "+-1"sv, "1.2.3"sv, "1e"sv, "e5"sv,
          "1,5"sv, "abc"sv, "3.5kg"sv, "true"sv}) {
        EXPECT_FALSE(parse_double(s).has_value()) << "'" << s << "'";
    }
}

TEST(UtilsDetectTypeTest, NarrowestType) {
    EXPECT_EQ(detect_type("true"), DType::Bool);
    EXPECT_EQ(detect_type("FALSE"), DType::Bool);
    EXPECT_EQ(detect_type("42"), DType::Int64);
    EXPECT_EQ(detect_type("-7"), DType::Int64);
    EXPECT_EQ(detect_type("4.2"), DType::Double);
    EXPECT_EQ(detect_type("1e3"), DType::Double);
    EXPECT_EQ(detect_type("hello"), DType::String);
}

TEST(UtilsDetectTypeTest, ZeroAndOneAreInts) {
    EXPECT_EQ(detect_type("0"), DType::Int64);
    EXPECT_EQ(detect_type("1"), DType::Int64);
}

TEST(UtilsDetectTypeTest, IntOverflowFallsBackToDouble) {
    EXPECT_EQ(detect_type("9223372036854775808"), DType::Double);
}

TEST(UtilsDetectTypeTest, NumberLikeStrings) {
    EXPECT_EQ(detect_type("1,000"), DType::String);
    EXPECT_EQ(detect_type("12abc"), DType::String);
    EXPECT_EQ(detect_type("inf"), DType::String);
}

TEST(UtilsPromoteTest, SameTypeIsUnchanged) {
    for (const auto t : {DType::Null, DType::Bool, DType::Int64, DType::Double,
                         DType::String}) {
        EXPECT_EQ(promote(t, t), t);
    }
}

TEST(UtilsPromoteTest, NullIsIdentity) {
    for (const auto t :
         {DType::Bool, DType::Int64, DType::Double, DType::String}) {
        EXPECT_EQ(promote(DType::Null, t), t);
        EXPECT_EQ(promote(t, DType::Null), t);
    }
}

TEST(UtilsPromoteTest, Widening) {
    EXPECT_EQ(promote(DType::Int64, DType::Double), DType::Double);
    EXPECT_EQ(promote(DType::Bool, DType::Int64), DType::String);
    EXPECT_EQ(promote(DType::Bool, DType::Double), DType::String);
    EXPECT_EQ(promote(DType::Int64, DType::String), DType::String);
    EXPECT_EQ(promote(DType::Double, DType::String), DType::String);
    EXPECT_EQ(promote(DType::Bool, DType::String), DType::String);
}

TEST(UtilsPromoteTest, Commutative) {
    const std::array all{DType::Null, DType::Bool, DType::Int64, DType::Double,
                         DType::String};
    for (const auto a : all) {
        for (const auto b : all) {
            EXPECT_EQ(promote(a, b), promote(b, a));
        }
    }
}

TEST(UtilsPromoteTest, UsableAtCompileTime) {
    static_assert(promote(DType::Int64, DType::Double) == DType::Double);
}

static DType infer(std::initializer_list<std::string_view> cells) {
    const std::vector<std::string_view> v(cells);
    return infer_type(v);
}

TEST(UtilsInferTypeTest, Uniform) {
    EXPECT_EQ(infer({"1", "2", "3"}), DType::Int64);
    EXPECT_EQ(infer({"1.5", "2.5"}), DType::Double);
    EXPECT_EQ(infer({"true", "False"}), DType::Bool);
    EXPECT_EQ(infer({"a", "b"}), DType::String);
}

TEST(UtilsInferTypeTest, IntsAndDoublesWidenToDouble) {
    EXPECT_EQ(infer({"1", "2.5", "3"}), DType::Double);
}

TEST(UtilsInferTypeTest, AnyStringMakesString) {
    EXPECT_EQ(infer({"1", "2", "x"}), DType::String);
    EXPECT_EQ(infer({"x", "1", "2"}), DType::String);
}

TEST(UtilsInferTypeTest, BoolAndNumberMakesString) {
    EXPECT_EQ(infer({"true", "1"}), DType::String);
}

TEST(UtilsInferTypeTest, NullsAreSkipped) {
    EXPECT_EQ(infer({"", "1", "NA", "2", "null"}), DType::Int64);
    EXPECT_EQ(infer({"NaN", "1.5", " "}), DType::Double);
    EXPECT_EQ(infer({"N/A", "true"}), DType::Bool);
}

TEST(UtilsInferTypeTest, AllNullIsString) {
    EXPECT_EQ(infer({"", "NA", "null"}), DType::String);
}

TEST(UtilsInferTypeTest, EmptySampleIsString) {
    EXPECT_EQ(infer({}), DType::String);
}

TEST(UtilsInferTypeTest, CustomNullTokens) {
    const std::vector cells{"1"sv, "-"sv, "2"sv};
    constexpr std::array tokens{"-"sv};
    EXPECT_EQ(infer_type(cells, tokens), DType::Int64);
    EXPECT_EQ(infer_type(cells), DType::String);
}

TEST(UtilsInferTypeTest, EmptyCellIsStringWithoutEmptyToken) {
    const std::vector cells{"1"sv, ""sv, "2"sv};
    constexpr std::array tokens{"NA"sv};
    EXPECT_EQ(infer_type(cells, tokens), DType::String);
}

TEST(UtilsInferTypeTest, HousingPriceColumn) {
    EXPECT_EQ(infer({"13300000", "12250000", "12250000", "12215000"}),
              DType::Int64);
}

TEST(UtilsTrimTest, OnlyAsciiWhitespaceIsTrimmed) {
    EXPECT_EQ(trim("\xC2\xA0x\xC2\xA0"), "\xC2\xA0x\xC2\xA0");
    EXPECT_EQ(trim("_x_"), "_x_");
}

TEST(UtilsTrimTest, SingleCharacter) {
    EXPECT_EQ(trim("x"), "x");
    EXPECT_EQ(trim(" "), "");
}

TEST(UtilsNullTest, DefaultTokenList) {
    EXPECT_EQ(CSVReader::default_null_tokens.size(), 7u);
    EXPECT_EQ(CSVReader::default_null_tokens[0], "");
}

TEST(UtilsNullTest, UsableAtCompileTime) {
    static_assert(is_null_token("NA"));
    static_assert(is_null_token("  "));
    static_assert(!is_null_token("x"));
}

TEST(UtilsNullTest, InnerWhitespaceIsNotIgnored) {
    EXPECT_FALSE(is_null_token("N / A"));
    EXPECT_FALSE(is_null_token("n ull"));
}

TEST(UtilsNullTest, TokensAreMatchedExactlyNotTrimmed) {
    constexpr std::array tokens{" NA "sv};
    EXPECT_FALSE(is_null_token("NA", tokens));
    EXPECT_FALSE(is_null_token(" NA ", tokens));
}

TEST(UtilsNullTest, PrefixOfTokenIsNotNull) {
    EXPECT_FALSE(is_null_token("N"));
    EXPECT_FALSE(is_null_token("nul"));
    EXPECT_FALSE(is_null_token("NAN"));
}

TEST(UtilsParseBoolTest, UsableAtCompileTime) {
    static_assert(parse_bool("true") == std::optional{true});
    static_assert(parse_bool(" FALSE ") == std::optional{false});
    static_assert(!parse_bool("1").has_value());
}

TEST(UtilsParseBoolTest, InnerWhitespaceRejected) {
    EXPECT_FALSE(parse_bool("tr ue").has_value());
}

TEST(UtilsParseIntTest, SignedZero) {
    EXPECT_EQ(parse_int64("-0"), std::optional<std::int64_t>{0});
    EXPECT_EQ(parse_int64("+0"), std::optional<std::int64_t>{0});
}

TEST(UtilsParseIntTest, ManyLeadingZeros) {
    EXPECT_EQ(parse_int64("000000000000000000000000001"),
              std::optional<std::int64_t>{1});
}

TEST(UtilsParseIntTest, SignSeparatedFromDigitsRejected) {
    EXPECT_FALSE(parse_int64("- 5").has_value());
    EXPECT_FALSE(parse_int64("+ 5").has_value());
    EXPECT_FALSE(parse_int64("5-").has_value());
}

TEST(UtilsParseIntTest, GroupingAndNonAsciiDigitsRejected) {
    EXPECT_FALSE(parse_int64("1_000").has_value());
    EXPECT_FALSE(parse_int64("1'000").has_value());
    EXPECT_FALSE(parse_int64("\xEF\xBC\x91").has_value());
}

TEST(UtilsParseIntTest, TrimsAllAsciiWhitespace) {
    EXPECT_EQ(parse_int64("\t-42\r\n"), std::optional<std::int64_t>{-42});
}

TEST(UtilsParseDoubleTest, NegativeZero) {
    const auto v = parse_double("-0.0");
    ASSERT_TRUE(v.has_value());
    EXPECT_EQ(*v, 0.0);
    EXPECT_TRUE(std::signbit(*v));
}

TEST(UtilsParseDoubleTest, UppercaseExponentAndSignedFraction) {
    EXPECT_EQ(parse_double("1E5"), std::optional{1e5});
    EXPECT_EQ(parse_double("+.5"), std::optional{0.5});
}

TEST(UtilsParseDoubleTest, LargestFiniteDouble) {
    EXPECT_EQ(parse_double("1.7976931348623157e308"),
              std::optional{std::numeric_limits<double>::max()});
}

TEST(UtilsParseDoubleTest, MoreRejects) {
    for (const auto s : {"0x1p3"sv, "- 1.5"sv, ".e1"sv, "1e+"sv, "nan(1)"sv,
                         "+inf"sv, "1.5 2"sv, "1..5"sv, "++1.5"sv}) {
        EXPECT_FALSE(parse_double(s).has_value()) << "'" << s << "'";
    }
}

TEST(UtilsDetectTypeTest, IgnoresSurroundingWhitespace) {
    EXPECT_EQ(detect_type(" 42 "), DType::Int64);
    EXPECT_EQ(detect_type("\ttrue "), DType::Bool);
    EXPECT_EQ(detect_type(" 1.5\r"), DType::Double);
}

TEST(UtilsDetectTypeTest, SignedValues) {
    EXPECT_EQ(detect_type("-0"), DType::Int64);
    EXPECT_EQ(detect_type("+1.5"), DType::Double);
}

TEST(UtilsDetectTypeTest, OutOfRangeDoubleIsString) {
    EXPECT_EQ(detect_type("1e400"), DType::String);
}

TEST(UtilsDetectTypeTest, NeverReturnsNull) {
    for (const auto s : {""sv, " "sv, "NA"sv, "null"sv}) {
        EXPECT_NE(detect_type(s), DType::Null) << "'" << s << "'";
    }
}

TEST(UtilsPromoteTest, Associative) {
    const std::array all{DType::Null, DType::Bool, DType::Int64, DType::Double,
                         DType::String};
    for (const auto a : all) {
        for (const auto b : all) {
            for (const auto c : all) {
                EXPECT_EQ(promote(promote(a, b), c), promote(a, promote(b, c)));
            }
        }
    }
}

TEST(UtilsPromoteTest, StringAbsorbsEverything) {
    for (const auto t : {DType::Null, DType::Bool, DType::Int64, DType::Double,
                         DType::String}) {
        EXPECT_EQ(promote(DType::String, t), DType::String);
    }
}

TEST(UtilsInferTypeTest, OrderDoesNotMatter) {
    const std::vector<std::vector<std::string_view>> cases{
        {"1", "2.5", "NA"},
        {"1", "true", ""},
        {"1", "x", "2.5"},
        {"true", "false", "null"},
    };
    for (auto cells : cases) {
        std::ranges::sort(cells);
        const auto expected = infer_type(cells);
        do {
            EXPECT_EQ(infer_type(cells), expected);
        } while (std::ranges::next_permutation(cells).found);
    }
}

TEST(UtilsInferTypeTest, WhitespaceAroundValues) {
    EXPECT_EQ(infer({" 1 ", "2 ", "\t3"}), DType::Int64);
}

TEST(UtilsInferTypeTest, ZeroAndOneColumnIsInt) {
    EXPECT_EQ(infer({"0", "1", "1", "0"}), DType::Int64);
}

TEST(UtilsInferTypeTest, BoolsWithNulls) {
    EXPECT_EQ(infer({"true", "NA", "false"}), DType::Bool);
}

TEST(UtilsInferTypeTest, IntOverflowWidensColumnToDouble) {
    EXPECT_EQ(infer({"1", "9223372036854775808"}), DType::Double);
}

TEST(UtilsInferTypeTest, OutOfRangeDoubleMakesString) {
    EXPECT_EQ(infer({"1.5", "1e400"}), DType::String);
}

TEST(UtilsInferTypeTest, LateStringStillWins) {
    std::vector<std::string_view> cells(1000, "1");
    cells.push_back("oops");
    EXPECT_EQ(infer_type(cells), DType::String);
}
