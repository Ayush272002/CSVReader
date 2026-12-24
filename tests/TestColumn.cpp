#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "csvreader/column.hpp"

using CSVReader::Column;
using namespace std::string_literals;

using IntCol = Column<std::int64_t>;
using DblCol = Column<double>;
using BoolCol = Column<bool>;
using StrCol = Column<std::string>;

template <typename C>
concept HasMean = requires(const C& c) { c.mean(); };

template <typename C>
concept HasSum = requires(const C& c) { c.sum(); };

template <typename C>
concept HasStd = requires(const C& c) { c.std(); };

TEST(ColumnTypeTest, AllowedTypes) {
    static_assert(CSVReader::ColumnType<std::int64_t>);
    static_assert(CSVReader::ColumnType<double>);
    static_assert(CSVReader::ColumnType<bool>);
    static_assert(CSVReader::ColumnType<std::string>);
}

TEST(ColumnTypeTest, RejectedTypes) {
    static_assert(!CSVReader::ColumnType<int>);
    static_assert(!CSVReader::ColumnType<float>);
    static_assert(!CSVReader::ColumnType<const char*>);
    static_assert(!CSVReader::ColumnType<std::string_view>);
}

TEST(ColumnTypeTest, StatsOnlyOnNumericColumns) {
    static_assert(HasMean<IntCol> && HasSum<IntCol> && HasStd<IntCol>);
    static_assert(HasMean<DblCol> && HasSum<DblCol> && HasStd<DblCol>);
    static_assert(!HasMean<BoolCol> && !HasSum<BoolCol> && !HasStd<BoolCol>);
    static_assert(!HasMean<StrCol> && !HasSum<StrCol> && !HasStd<StrCol>);
}

TEST(ColumnTypeTest, StorageType) {
    static_assert(std::is_same_v<IntCol::value_type, std::int64_t>);
    static_assert(std::is_same_v<IntCol::storage_type, std::int64_t>);
    static_assert(std::is_same_v<DblCol::storage_type, double>);
    static_assert(std::is_same_v<StrCol::storage_type, std::string>);
    static_assert(std::is_same_v<BoolCol::value_type, bool>);
    static_assert(std::is_same_v<BoolCol::storage_type, std::uint8_t>);
}

TEST(ColumnConstructTest, DefaultIsEmpty) {
    const IntCol c;
    EXPECT_TRUE(c.empty());
    EXPECT_EQ(c.size(), 0u);
    EXPECT_EQ(c.name(), "");
    EXPECT_EQ(c.null_count(), 0u);
    EXPECT_EQ(c.count(), 0u);
}

TEST(ColumnConstructTest, NameOnly) {
    const IntCol c("price");
    EXPECT_EQ(c.name(), "price");
    EXPECT_TRUE(c.empty());
}

TEST(ColumnConstructTest, FromValuesHasNoNulls) {
    const IntCol c("x", std::vector<std::int64_t>{1, 2, 3});
    EXPECT_EQ(c.size(), 3u);
    EXPECT_FALSE(c.empty());
    EXPECT_EQ(c.null_count(), 0u);
    EXPECT_EQ(c.count(), 3u);
    EXPECT_EQ(c[0], std::optional<std::int64_t>{1});
    EXPECT_EQ(c[2], std::optional<std::int64_t>{3});
}

TEST(ColumnConstructTest, FromOptionals) {
    const DblCol c("x", std::vector<std::optional<double>>{1.5, std::nullopt,
                                                           2.5, std::nullopt});
    EXPECT_EQ(c.size(), 4u);
    EXPECT_EQ(c.null_count(), 2u);
    EXPECT_EQ(c.count(), 2u);
    EXPECT_FALSE(c.is_null(0));
    EXPECT_TRUE(c.is_null(1));
    EXPECT_FALSE(c.is_null(2));
    EXPECT_TRUE(c.is_null(3));
}

TEST(ColumnConstructTest, StringColumn) {
    const StrCol c("city", std::vector{"a"s, "bb"s, "ccc"s});
    EXPECT_EQ(c.size(), 3u);
    EXPECT_EQ(c[1], std::optional{"bb"s});
}

TEST(ColumnPushTest, PushBackAndNull) {
    IntCol c("x");
    c.push_back(10);
    c.push_null();
    c.push_back(30);

    EXPECT_EQ(c.size(), 3u);
    EXPECT_EQ(c.null_count(), 1u);
    EXPECT_EQ(c.count(), 2u);
    EXPECT_EQ(c[0], std::optional<std::int64_t>{10});
    EXPECT_EQ(c[1], std::nullopt);
    EXPECT_EQ(c[2], std::optional<std::int64_t>{30});
}

TEST(ColumnPushTest, AllNull) {
    StrCol c("x");
    c.push_null();
    c.push_null();
    EXPECT_EQ(c.size(), 2u);
    EXPECT_EQ(c.null_count(), 2u);
    EXPECT_EQ(c.count(), 0u);
}

TEST(ColumnAccessTest, NullReadsAsNullopt) {
    const IntCol c("x",
                   std::vector<std::optional<std::int64_t>>{std::nullopt, 5});
    EXPECT_FALSE(c[0].has_value());
    EXPECT_EQ(c[1], std::optional<std::int64_t>{5});
}

TEST(ColumnAccessTest, OutOfRange) {
    const IntCol c("x", std::vector<std::int64_t>{1, 2});
    EXPECT_FALSE(c[2].has_value());
    EXPECT_FALSE(c[100].has_value());
    EXPECT_TRUE(c.is_null(2));
}

TEST(ColumnAccessTest, ZeroIsNotNull) {
    const IntCol c("x", std::vector<std::int64_t>{0});
    EXPECT_FALSE(c.is_null(0));
    EXPECT_EQ(c[0], std::optional<std::int64_t>{0});
}

TEST(ColumnAccessTest, EmptyStringIsNotNull) {
    const StrCol c("x", std::vector{""s});
    EXPECT_FALSE(c.is_null(0));
    EXPECT_EQ(c[0], std::optional{""s});
}

TEST(ColumnAccessTest, BoolValues) {
    const BoolCol c(
        "flag", std::vector<std::optional<bool>>{true, false, std::nullopt});
    EXPECT_EQ(c[0], std::optional{true});
    EXPECT_EQ(c[1], std::optional{false});
    EXPECT_FALSE(c[2].has_value());
}

TEST(ColumnDataTest, ContiguousSpan) {
    const IntCol c("x", std::vector<std::int64_t>{4, 5, 6});
    const std::span<const std::int64_t> d = c.data();
    ASSERT_EQ(d.size(), 3u);
    EXPECT_EQ(d[0], 4);
    EXPECT_EQ(d[1], 5);
    EXPECT_EQ(d[2], 6);
    EXPECT_EQ(&d[1], &d[0] + 1);
}

TEST(ColumnDataTest, SpanCoversNullSlots) {
    const DblCol c("x",
                   std::vector<std::optional<double>>{1.0, std::nullopt, 3.0});
    const auto d = c.data();
    ASSERT_EQ(d.size(), 3u);
    EXPECT_EQ(d[0], 1.0);
    EXPECT_EQ(d[1], 0.0);
    EXPECT_EQ(d[2], 3.0);
}

TEST(ColumnDataTest, SpanIsStableAcrossCalls) {
    const IntCol c("x", std::vector<std::int64_t>{1, 2});
    EXPECT_EQ(c.data().data(), c.data().data());
}

TEST(ColumnDataTest, BoolStoredAsBytes) {
    const BoolCol c("x", std::vector{true, false, true});
    const std::span<const std::uint8_t> d = c.data();
    ASSERT_EQ(d.size(), 3u);
    EXPECT_EQ(d[0], 1);
    EXPECT_EQ(d[1], 0);
    EXPECT_EQ(d[2], 1);
}

TEST(ColumnDataTest, EmptyColumnHasEmptySpan) {
    const DblCol c("x");
    EXPECT_TRUE(c.data().empty());
}

TEST(ColumnSumTest, Int) {
    const IntCol c("x", std::vector<std::int64_t>{1, 2, 3, 4});
    EXPECT_EQ(c.sum(), 10);
    static_assert(std::is_same_v<decltype(c.sum()), std::int64_t>);
}

TEST(ColumnSumTest, Double) {
    const DblCol c("x", std::vector{0.5, 1.5, 2.0});
    EXPECT_DOUBLE_EQ(c.sum(), 4.0);
}

TEST(ColumnSumTest, SkipsNulls) {
    const IntCol c(
        "x", std::vector<std::optional<std::int64_t>>{5, std::nullopt, 7});
    EXPECT_EQ(c.sum(), 12);
}

TEST(ColumnSumTest, EmptyAndAllNullAreZero) {
    EXPECT_EQ(IntCol("x").sum(), 0);
    const DblCol c("x", std::vector<std::optional<double>>{std::nullopt});
    EXPECT_EQ(c.sum(), 0.0);
}

TEST(ColumnSumTest, LargeInts) {
    const IntCol c("x",
                   std::vector<std::int64_t>{4'000'000'000LL, 4'000'000'000LL});
    EXPECT_EQ(c.sum(), 8'000'000'000LL);
}

TEST(ColumnMeanTest, Int) {
    const IntCol c("x", std::vector<std::int64_t>{1, 2, 3, 4});
    ASSERT_TRUE(c.mean().has_value());
    EXPECT_DOUBLE_EQ(*c.mean(), 2.5);
}

TEST(ColumnMeanTest, Double) {
    const DblCol c("x", std::vector{1.0, 2.0, 6.0});
    EXPECT_DOUBLE_EQ(*c.mean(), 3.0);
}

TEST(ColumnMeanTest, SkipsNulls) {
    const DblCol c("x", std::vector<std::optional<double>>{2.0, std::nullopt,
                                                           4.0, std::nullopt});
    EXPECT_DOUBLE_EQ(*c.mean(), 3.0);
}

TEST(ColumnMeanTest, EmptyAndAllNullAreNullopt) {
    EXPECT_FALSE(DblCol("x").mean().has_value());
    const IntCol c("x", std::vector<std::optional<std::int64_t>>{std::nullopt,
                                                                 std::nullopt});
    EXPECT_FALSE(c.mean().has_value());
}

TEST(ColumnStdTest, SampleStandardDeviation) {
    const DblCol c("x", std::vector{2.0, 4.0, 4.0, 4.0, 5.0, 5.0, 7.0, 9.0});
    ASSERT_TRUE(c.std().has_value());
    EXPECT_NEAR(*c.std(), 2.138089935299395, 1e-12);
}

TEST(ColumnStdTest, Int) {
    const IntCol c("x", std::vector<std::int64_t>{1, 2, 3});
    EXPECT_DOUBLE_EQ(*c.std(), 1.0);
}

TEST(ColumnStdTest, ConstantIsZero) {
    const DblCol c("x", std::vector{3.0, 3.0, 3.0});
    EXPECT_DOUBLE_EQ(*c.std(), 0.0);
}

TEST(ColumnStdTest, SkipsNulls) {
    const IntCol c("x", std::vector<std::optional<std::int64_t>>{
                            1, std::nullopt, 2, 3, std::nullopt});
    EXPECT_DOUBLE_EQ(*c.std(), 1.0);
}

TEST(ColumnStdTest, NeedsTwoValues) {
    EXPECT_FALSE(DblCol("x").std().has_value());
    EXPECT_FALSE(DblCol("x", std::vector{1.0}).std().has_value());
    const DblCol c("x", std::vector<std::optional<double>>{1.0, std::nullopt});
    EXPECT_FALSE(c.std().has_value());
}

TEST(ColumnMinMaxTest, Int) {
    const IntCol c("x", std::vector<std::int64_t>{3, -1, 7, 2});
    EXPECT_EQ(c.min(), std::optional<std::int64_t>{-1});
    EXPECT_EQ(c.max(), std::optional<std::int64_t>{7});
}

TEST(ColumnMinMaxTest, Double) {
    const DblCol c("x", std::vector{0.5, -2.25, 9.75});
    EXPECT_EQ(c.min(), std::optional{-2.25});
    EXPECT_EQ(c.max(), std::optional{9.75});
}

TEST(ColumnMinMaxTest, SkipsNullsEvenWhenStoredValueIsSmaller) {
    const IntCol c(
        "x", std::vector<std::optional<std::int64_t>>{5, std::nullopt, 8});
    EXPECT_EQ(c.min(), std::optional<std::int64_t>{5});
    EXPECT_EQ(c.max(), std::optional<std::int64_t>{8});
}

TEST(ColumnMinMaxTest, AllNegativeWithNull) {
    const IntCol c(
        "x", std::vector<std::optional<std::int64_t>>{-5, std::nullopt, -8});
    EXPECT_EQ(c.max(), std::optional<std::int64_t>{-5});
}

TEST(ColumnMinMaxTest, Strings) {
    const StrCol c("x", std::vector{"pear"s, "apple"s, "zebra"s});
    EXPECT_EQ(c.min(), std::optional{"apple"s});
    EXPECT_EQ(c.max(), std::optional{"zebra"s});
}

TEST(ColumnMinMaxTest, Bools) {
    const BoolCol c("x", std::vector{true, false, true});
    EXPECT_EQ(c.min(), std::optional{false});
    EXPECT_EQ(c.max(), std::optional{true});
}

TEST(ColumnMinMaxTest, EmptyAndAllNullAreNullopt) {
    EXPECT_FALSE(IntCol("x").min().has_value());
    EXPECT_FALSE(IntCol("x").max().has_value());
    const StrCol c("x", std::vector<std::optional<std::string>>{std::nullopt});
    EXPECT_FALSE(c.min().has_value());
    EXPECT_FALSE(c.max().has_value());
}

TEST(ColumnMinMaxTest, Int64Limits) {
    constexpr auto lo = std::numeric_limits<std::int64_t>::min();
    constexpr auto hi = std::numeric_limits<std::int64_t>::max();
    const IntCol c("x", std::vector<std::int64_t>{0, hi, lo});
    EXPECT_EQ(c.min(), std::optional{lo});
    EXPECT_EQ(c.max(), std::optional{hi});
}

TEST(ColumnUniqueTest, FirstAppearanceOrder) {
    const IntCol c("x", std::vector<std::int64_t>{3, 1, 3, 2, 1});
    EXPECT_EQ(c.unique(), (std::vector<std::int64_t>{3, 1, 2}));
}

TEST(ColumnUniqueTest, SkipsNulls) {
    const StrCol c("x", std::vector<std::optional<std::string>>{
                            "b"s, std::nullopt, "a"s, "b"s, std::nullopt});
    EXPECT_EQ(c.unique(), (std::vector{"b"s, "a"s}));
}

TEST(ColumnUniqueTest, NullDoesNotLookLikeDefaultValue) {
    const IntCol c("x", std::vector<std::optional<std::int64_t>>{
                            std::nullopt, 0, std::nullopt});
    EXPECT_EQ(c.unique(), (std::vector<std::int64_t>{0}));
}

TEST(ColumnUniqueTest, Bools) {
    const BoolCol c("x", std::vector{false, false, true});
    EXPECT_EQ(c.unique(), (std::vector{false, true}));
}

TEST(ColumnUniqueTest, EmptyAndAllNull) {
    EXPECT_TRUE(DblCol("x").unique().empty());
    const DblCol c("x", std::vector<std::optional<double>>{std::nullopt});
    EXPECT_TRUE(c.unique().empty());
}

TEST(ColumnValueCountsTest, SortedByCountDescending) {
    const StrCol c("x", std::vector{"a"s, "b"s, "b"s, "c"s, "b"s, "c"s});
    const std::vector<std::pair<std::string, std::size_t>> expected{
        {"b", 3}, {"c", 2}, {"a", 1}};
    EXPECT_EQ(c.value_counts(), expected);
}

TEST(ColumnValueCountsTest, TiesKeepFirstAppearanceOrder) {
    const IntCol c("x", std::vector<std::int64_t>{5, 9, 1, 9, 5, 1});
    const std::vector<std::pair<std::int64_t, std::size_t>> expected{
        {5, 2}, {9, 2}, {1, 2}};
    EXPECT_EQ(c.value_counts(), expected);
}

TEST(ColumnValueCountsTest, SkipsNulls) {
    const IntCol c("x", std::vector<std::optional<std::int64_t>>{
                            std::nullopt, 0, std::nullopt, std::nullopt});
    const std::vector<std::pair<std::int64_t, std::size_t>> expected{{0, 1}};
    EXPECT_EQ(c.value_counts(), expected);
}

TEST(ColumnValueCountsTest, CountsSumToNonNullCount) {
    const DblCol c("x", std::vector<std::optional<double>>{
                            1.0, 2.0, std::nullopt, 1.0, 3.0, 1.0});
    std::size_t total = 0;
    for (const auto& [v, n] : c.value_counts()) total += n;
    EXPECT_EQ(total, c.count());
}

TEST(ColumnValueCountsTest, Empty) {
    EXPECT_TRUE(StrCol("x").value_counts().empty());
}

TEST(ColumnCopyTest, CopyIsIndependent) {
    IntCol a("x", std::vector<std::int64_t>{1, 2});
    IntCol b = a;
    b.push_null();
    EXPECT_EQ(a.size(), 2u);
    EXPECT_EQ(a.null_count(), 0u);
    EXPECT_EQ(b.size(), 3u);
    EXPECT_EQ(b.null_count(), 1u);
}

TEST(ColumnCopyTest, MoveKeepsContents) {
    StrCol a("x", std::vector{"one"s, "two"s});
    const StrCol b = std::move(a);
    EXPECT_EQ(b.name(), "x");
    EXPECT_EQ(b.size(), 2u);
    EXPECT_EQ(b[1], std::optional{"two"s});
}

TEST(ColumnConstructTest, FromEmptyVectors) {
    const IntCol a("x", std::vector<std::int64_t>{});
    const IntCol b("x", std::vector<std::optional<std::int64_t>>{});
    EXPECT_TRUE(a.empty());
    EXPECT_TRUE(b.empty());
    EXPECT_EQ(b.null_count(), 0u);
}

TEST(ColumnConstructTest, NamesArePreservedVerbatim) {
    EXPECT_EQ(IntCol("total price").name(), "total price");
    EXPECT_EQ(IntCol("pr\xC3\xAD"
                     "ce")
                  .name(),
              "pr\xC3\xAD"
              "ce");
    EXPECT_EQ(IntCol("").name(), "");
}

TEST(ColumnPushTest, PushOntoConstructedColumn) {
    IntCol c("x", std::vector<std::int64_t>{1, 2});
    c.push_null();
    c.push_back(4);
    EXPECT_EQ(c.size(), 4u);
    EXPECT_EQ(c.null_count(), 1u);
    EXPECT_EQ(c[3], std::optional<std::int64_t>{4});
    EXPECT_EQ(c.sum(), 7);
}

TEST(ColumnPushTest, LargeColumnKeepsCountsAndStats) {
    IntCol c("x");
    std::int64_t expected_sum = 0;
    std::size_t expected_nulls = 0;
    for (std::int64_t i = 0; i < 10'000; ++i) {
        if (i % 3 == 0) {
            c.push_null();
            ++expected_nulls;
        } else {
            c.push_back(i);
            expected_sum += i;
        }
    }
    EXPECT_EQ(c.size(), 10'000u);
    EXPECT_EQ(c.null_count(), expected_nulls);
    EXPECT_EQ(c.count() + c.null_count(), c.size());
    EXPECT_EQ(c.sum(), expected_sum);
    EXPECT_DOUBLE_EQ(*c.mean(), static_cast<double>(expected_sum) /
                                    static_cast<double>(c.count()));
    EXPECT_EQ(c.min(), std::optional<std::int64_t>{1});
    EXPECT_EQ(c.max(), std::optional<std::int64_t>{9'998});
    EXPECT_EQ(c.unique().size(), c.count());
}

TEST(ColumnPushTest, CountPlusNullsAlwaysEqualsSize) {
    StrCol c("x");
    for (int i = 0; i < 50; ++i) {
        if (i % 4 == 1)
            c.push_null();
        else
            c.push_back(std::to_string(i));
        EXPECT_EQ(c.count() + c.null_count(), c.size());
    }
}

TEST(ColumnAccessTest, MaxIndexIsOutOfRange) {
    const IntCol c("x", std::vector<std::int64_t>{1});
    EXPECT_FALSE(c[std::numeric_limits<std::size_t>::max()].has_value());
    EXPECT_TRUE(c.is_null(std::numeric_limits<std::size_t>::max()));
}

TEST(ColumnAccessTest, EmptyColumnAccess) {
    const DblCol c("x");
    EXPECT_FALSE(c[0].has_value());
    EXPECT_TRUE(c.is_null(0));
}

TEST(ColumnAccessTest, LongAndUnicodeStringsPreserved) {
    const std::string long_str(1000, 'z');
    const std::string unicode = "h\xC3\xA9llo \xE4\xB8\x96\xE7\x95\x8C";
    const StrCol c("x", std::vector{long_str, unicode});
    EXPECT_EQ(c[0], std::optional{long_str});
    EXPECT_EQ(c[1], std::optional{unicode});
}

TEST(ColumnAccessTest, ExplicitNanIsAValueNotANull) {
    DblCol c("x");
    c.push_back(std::numeric_limits<double>::quiet_NaN());
    EXPECT_FALSE(c.is_null(0));
    EXPECT_EQ(c.count(), 1u);
    ASSERT_TRUE(c[0].has_value());
    EXPECT_TRUE(std::isnan(*c[0]));
    ASSERT_TRUE(c.mean().has_value());
    EXPECT_TRUE(std::isnan(*c.mean()));
}

TEST(ColumnDataTest, SpanReflectsPushesWhenFetchedAgain) {
    IntCol c("x", std::vector<std::int64_t>{1});
    c.push_back(2);
    c.push_null();
    const auto d = c.data();
    ASSERT_EQ(d.size(), 3u);
    EXPECT_EQ(d[1], 2);
    EXPECT_EQ(d[2], 0);
}

TEST(ColumnDataTest, StringNullSlotIsEmptyString) {
    const StrCol c("x", std::vector<std::optional<std::string>>{std::nullopt});
    EXPECT_EQ(c.data()[0], "");
}

TEST(ColumnSumTest, CancellingValues) {
    constexpr auto hi = std::numeric_limits<std::int64_t>::max();
    const IntCol c("x", std::vector<std::int64_t>{hi, -hi});
    EXPECT_EQ(c.sum(), 0);
    EXPECT_EQ(c.mean(), std::optional{0.0});
}

TEST(ColumnMeanTest, InfinityPropagates) {
    const DblCol c("x",
                   std::vector{1.0, std::numeric_limits<double>::infinity()});
    EXPECT_EQ(c.mean(), std::optional{std::numeric_limits<double>::infinity()});
    EXPECT_EQ(c.max(), std::optional{std::numeric_limits<double>::infinity()});
}

TEST(ColumnStdTest, TwoValues) {
    const DblCol c("x", std::vector{1.0, 3.0});
    EXPECT_DOUBLE_EQ(*c.std(), std::sqrt(2.0));
}

TEST(ColumnMinMaxTest, EmptyStringIsSmallest) {
    const StrCol c("x", std::vector{"b"s, ""s, "a"s});
    EXPECT_EQ(c.min(), std::optional{""s});
}

TEST(ColumnMinMaxTest, SingleValue) {
    const DblCol c("x", std::vector<std::optional<double>>{std::nullopt, 2.5});
    EXPECT_EQ(c.min(), std::optional{2.5});
    EXPECT_EQ(c.max(), std::optional{2.5});
}

TEST(ColumnMinMaxTest, AllBoolsFalse) {
    const BoolCol c("x", std::vector{false, false});
    EXPECT_EQ(c.max(), std::optional{false});
}

TEST(ColumnUniqueTest, Doubles) {
    const DblCol c("x", std::vector{1.5, 2.5, 1.5, 0.5});
    EXPECT_EQ(c.unique(), (std::vector{1.5, 2.5, 0.5}));
}

TEST(ColumnUniqueTest, NegativeAndPositiveZeroAreOneValue) {
    const DblCol c("x", std::vector{-0.0, 0.0});
    EXPECT_EQ(c.unique().size(), 1u);
}

TEST(ColumnUniqueTest, AllSame) {
    const StrCol c("x", std::vector(5, "same"s));
    EXPECT_EQ(c.unique(), (std::vector{"same"s}));
}

TEST(ColumnUniqueTest, CaseSensitiveStrings) {
    const StrCol c("x", std::vector{"a"s, "A"s, "a"s});
    EXPECT_EQ(c.unique(), (std::vector{"a"s, "A"s}));
}

TEST(ColumnValueCountsTest, Bools) {
    const BoolCol c(
        "x", std::vector<std::optional<bool>>{false, true, true, std::nullopt});
    const std::vector<std::pair<bool, std::size_t>> expected{{true, 2},
                                                             {false, 1}};
    EXPECT_EQ(c.value_counts(), expected);
}

TEST(ColumnValueCountsTest, SingleValueRepeated) {
    const IntCol c("x", std::vector<std::int64_t>(7, 3));
    const std::vector<std::pair<std::int64_t, std::size_t>> expected{{3, 7}};
    EXPECT_EQ(c.value_counts(), expected);
}

TEST(ColumnValueCountsTest, StringCountsSumToNonNullCount) {
    const StrCol c("x", std::vector<std::optional<std::string>>{
                            "a"s, std::nullopt, "b"s, "a"s, ""s, std::nullopt});
    std::size_t total = 0;
    for (const auto& [v, n] : c.value_counts()) total += n;
    EXPECT_EQ(total, c.count());
    EXPECT_EQ(c.value_counts().front(),
              (std::pair<std::string, std::size_t>{"a", 2}));
}

TEST(ColumnValuesTest, CanBeIteratedTwice) {
    const IntCol c(
        "x", std::vector<std::optional<std::int64_t>>{1, std::nullopt, 2});
    std::vector<std::int64_t> first;
    std::vector<std::int64_t> second;
    for (const auto x : c.values()) first.push_back(x);
    for (const auto x : c.values()) second.push_back(x);
    EXPECT_EQ(first, second);
    EXPECT_EQ(std::ranges::distance(c.values()), 2);
}

TEST(ColumnValuesTest, AllNullYieldsNothing) {
    const DblCol c("x", std::vector<std::optional<double>>(4, std::nullopt));
    EXPECT_TRUE(std::ranges::empty(c.values()));
}

TEST(ColumnCopyTest, CopyAssignmentIsIndependent) {
    const StrCol a("a", std::vector{"x"s});
    StrCol b("b");
    b = a;
    b.push_back("y");
    EXPECT_EQ(b.name(), "a");
    EXPECT_EQ(a.size(), 1u);
    EXPECT_EQ(b.size(), 2u);
}

TEST(ColumnSliceTest, MiddleRange) {
    const IntCol c("x", std::vector<std::optional<std::int64_t>>{
                            1, std::nullopt, 3, 4, std::nullopt});
    const auto s = c.slice(1, 3);
    EXPECT_EQ(s.name(), "x");
    ASSERT_EQ(s.size(), 3u);
    EXPECT_TRUE(s.is_null(0));
    EXPECT_EQ(s[1], std::optional<std::int64_t>{3});
    EXPECT_EQ(s.null_count(), 1u);
}

TEST(ColumnSliceTest, ClampsToSize) {
    const IntCol c("x", std::vector<std::int64_t>{1, 2, 3});
    EXPECT_EQ(c.slice(2, 100).size(), 1u);
    EXPECT_EQ(c.slice(3, 1).size(), 0u);
    EXPECT_EQ(c.slice(100, 1).size(), 0u);
    EXPECT_EQ(c.slice(0, std::numeric_limits<std::size_t>::max()).size(), 3u);
}

TEST(ColumnSliceTest, ZeroCount) {
    const StrCol c("x", std::vector{"a"s});
    const auto s = c.slice(0, 0);
    EXPECT_TRUE(s.empty());
    EXPECT_EQ(s.name(), "x");
}

TEST(ColumnSliceTest, BoolSliceKeepsValues) {
    const BoolCol c("x", std::vector{true, false, true});
    const auto s = c.slice(1, 2);
    EXPECT_EQ(s[0], std::optional{false});
    EXPECT_EQ(s[1], std::optional{true});
}

TEST(ColumnTakeTest, PicksRowsInOrder) {
    const StrCol c(
        "x", std::vector<std::optional<std::string>>{"a"s, std::nullopt, "c"s});
    const std::vector<std::size_t> rows{2, 0, 1, 2};
    const auto t = c.take(rows);
    ASSERT_EQ(t.size(), 4u);
    EXPECT_EQ(t[0], std::optional{"c"s});
    EXPECT_EQ(t[1], std::optional{"a"s});
    EXPECT_TRUE(t.is_null(2));
    EXPECT_EQ(t[3], std::optional{"c"s});
    EXPECT_EQ(t.null_count(), 1u);
}

TEST(ColumnTakeTest, EmptySelection) {
    const IntCol c("x", std::vector<std::int64_t>{1, 2});
    const auto t = c.take(std::span<const std::size_t>{});
    EXPECT_TRUE(t.empty());
    EXPECT_EQ(t.name(), "x");
}

TEST(ColumnTakeTest, OutOfRangeThrows) {
    const IntCol c("x", std::vector<std::int64_t>{1});
    const std::vector<std::size_t> rows{0, 1};
    EXPECT_THROW((void)c.take(rows), std::out_of_range);
}

TEST(ColumnTakeTest, OriginalUnchanged) {
    const DblCol c("x", std::vector{1.0, 2.0});
    const std::vector<std::size_t> rows{1};
    (void)c.take(rows);
    EXPECT_EQ(c.size(), 2u);
}

template <typename C>
concept ValuesOnRvalue = requires { std::declval<C>().values(); };

template <typename C>
concept DataOnConstRvalue = requires { std::declval<const C&&>().data(); };

TEST(ColumnTemporaryTest, DataOfTemporaryIsMovedOut) {
    static_assert(std::is_same_v<decltype(IntCol("x").data()),
                                 std::vector<std::int64_t>>);
    static_assert(std::is_same_v<decltype(std::declval<const IntCol&>().data()),
                                 std::span<const std::int64_t>>);
    const auto values = IntCol("x", std::vector<std::int64_t>{4, 5}).data();
    EXPECT_EQ(values, (std::vector<std::int64_t>{4, 5}));
}

TEST(ColumnTemporaryTest, BoolDataOfTemporaryIsBytes) {
    const auto bytes = BoolCol("b", std::vector{true, false}).data();
    EXPECT_EQ(bytes, (std::vector<std::uint8_t>{1, 0}));
}

TEST(ColumnTemporaryTest, NameOfTemporaryIsMovedOut) {
    static_assert(std::is_same_v<decltype(IntCol("x").name()), std::string>);
    static_assert(std::is_same_v<decltype(std::declval<const IntCol&>().name()),
                                 const std::string&>);
    const std::string name = StrCol(std::string(100, 'n')).name();
    EXPECT_EQ(name, std::string(100, 'n'));
}

TEST(ColumnTemporaryTest, ValuesViewOnlyOnLvalues) {
    static_assert(!ValuesOnRvalue<IntCol>);
    static_assert(!ValuesOnRvalue<const IntCol>);
    static_assert(ValuesOnRvalue<IntCol&>);
    static_assert(ValuesOnRvalue<const IntCol&>);
}

TEST(ColumnTemporaryTest, ConstRvalueAccessIsDeleted) {
    static_assert(!DataOnConstRvalue<IntCol>);
    static_assert(!DataOnConstRvalue<StrCol>);
}

TEST(ColumnTemporaryTest, StatsStillWorkOnTemporaries) {
    EXPECT_EQ(IntCol("x", std::vector<std::int64_t>{1, 2, 3}).sum(), 6);
    EXPECT_EQ(DblCol("x", std::vector{1.0, 3.0}).mean(), std::optional{2.0});
    EXPECT_EQ(CSVReader::stats::median(DblCol("x", std::vector{1.0, 3.0})),
              std::optional{2.0});
}

TEST(ColumnReserveTest, ReserveGrowsCapacityWithoutChangingContents) {
    IntCol c("x", std::vector<std::int64_t>{1, 2});
    c.reserve(1000);
    EXPECT_GE(c.capacity(), 1000u);
    EXPECT_EQ(c.size(), 2u);
    EXPECT_EQ(c[1], std::optional<std::int64_t>{2});
}

TEST(ColumnReserveTest, PushingWithinCapacityKeepsDataPointer) {
    DblCol c("x");
    c.reserve(64);
    c.push_back(1.0);
    const auto* before = c.data().data();
    for (int i = 0; i < 63; ++i) c.push_null();
    EXPECT_EQ(c.data().data(), before);
    EXPECT_EQ(c.null_count(), 63u);
}

TEST(ColumnReserveTest, ReserveSmallerIsHarmless) {
    StrCol c("x", std::vector{"a"s, "b"s, "c"s});
    c.reserve(0);
    EXPECT_EQ(c.size(), 3u);
    EXPECT_EQ(c.unique(), (std::vector{"a"s, "b"s, "c"s}));
}
