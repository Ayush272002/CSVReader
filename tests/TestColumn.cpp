#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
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
