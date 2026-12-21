#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <list>
#include <numeric>
#include <optional>
#include <random>
#include <ranges>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

#include "csvreader/column.hpp"
#include "csvreader/stats.hpp"

using CSVReader::Column;
using namespace std::string_literals;
namespace stats = CSVReader::stats;

using IntCol = Column<std::int64_t>;
using DblCol = Column<double>;
using BoolCol = Column<bool>;
using StrCol = Column<std::string>;

using OptD = std::optional<double>;
using OptI = std::optional<std::int64_t>;

template <typename R>
concept CanMean = requires(const R& r) { stats::mean(r); };

template <typename R>
concept CanSum = requires(const R& r) { stats::sum(r); };

template <typename R>
concept CanMedian = requires(const R& r) { stats::median(r); };

template <typename R>
concept CanMin = requires(const R& r) { stats::min(r); };

TEST(StatsConceptTest, NumericRanges) {
    static_assert(CanMean<std::vector<double>>);
    static_assert(CanMean<std::vector<std::int64_t>>);
    static_assert(CanMean<std::vector<int>>);
    static_assert(CanMean<std::vector<float>>);
    static_assert(CanMean<std::vector<OptD>>);
    static_assert(CanMean<std::span<const std::int64_t>>);
    static_assert(CanMean<std::array<double, 3>>);
    static_assert(CanMean<std::list<double>>);
}

TEST(StatsConceptTest, NonNumericRangesRejected) {
    static_assert(!CanMean<std::vector<std::string>>);
    static_assert(!CanMean<std::vector<bool>>);
    static_assert(!CanMean<std::vector<std::optional<bool>>>);
    static_assert(!CanSum<std::vector<std::string>>);
    static_assert(!CanMedian<std::vector<std::string>>);
    static_assert(!CanMean<double>);
}

TEST(StatsConceptTest, MinMaxNeedOnlyOrdering) {
    static_assert(CanMin<std::vector<std::string>>);
    static_assert(CanMin<std::vector<bool>>);
    static_assert(CanMin<std::vector<std::optional<std::string>>>);
}

TEST(StatsConceptTest, ColumnOverloads) {
    static_assert(CanMean<IntCol> && CanSum<IntCol> && CanMedian<IntCol>);
    static_assert(CanMean<DblCol> && CanSum<DblCol> && CanMedian<DblCol>);
    static_assert(!CanMean<BoolCol> && !CanSum<BoolCol>);
    static_assert(!CanMean<StrCol> && !CanSum<StrCol> && !CanMedian<StrCol>);
    static_assert(CanMin<StrCol> && CanMin<BoolCol>);
}

TEST(StatsCountTest, PlainRangeCountsEverything) {
    EXPECT_EQ(stats::count(std::vector{1.0, 2.0, 3.0}), 3u);
    EXPECT_EQ(stats::count(std::vector<double>{}), 0u);
}

TEST(StatsCountTest, SkipsNullopt) {
    const std::vector<OptD> v{1.0, std::nullopt, 3.0, std::nullopt};
    EXPECT_EQ(stats::count(v), 2u);
}

TEST(StatsCountTest, StringsCount) {
    const std::vector<std::optional<std::string>> v{"a"s, std::nullopt};
    EXPECT_EQ(stats::count(v), 1u);
}

TEST(StatsSumTest, Ints) {
    EXPECT_EQ(stats::sum(std::vector<std::int64_t>{1, 2, 3, 4}), 10);
}

TEST(StatsSumTest, Doubles) {
    EXPECT_DOUBLE_EQ(stats::sum(std::vector{0.5, 1.25, 2.25}), 4.0);
}

TEST(StatsSumTest, IntegralSumsAsInt64) {
    const std::vector<int> v{2'000'000'000, 2'000'000'000};
    const auto s = stats::sum(v);
    static_assert(std::is_same_v<decltype(s), const std::int64_t>);
    EXPECT_EQ(s, 4'000'000'000LL);
}

TEST(StatsSumTest, FloatingSumsAsDouble) {
    const auto s = stats::sum(std::vector<float>{0.5f, 0.25f});
    static_assert(std::is_same_v<decltype(s), const double>);
    EXPECT_DOUBLE_EQ(s, 0.75);
}

TEST(StatsSumTest, SkipsNullopt) {
    const std::vector<OptI> v{5, std::nullopt, 7};
    EXPECT_EQ(stats::sum(v), 12);
}

TEST(StatsSumTest, EmptyAndAllNullAreZero) {
    EXPECT_EQ(stats::sum(std::vector<std::int64_t>{}), 0);
    EXPECT_EQ(stats::sum(std::vector<OptD>{std::nullopt}), 0.0);
}

TEST(StatsMeanTest, Ints) {
    EXPECT_EQ(stats::mean(std::vector<std::int64_t>{1, 2, 3, 4}), OptD{2.5});
}

TEST(StatsMeanTest, Doubles) {
    EXPECT_EQ(stats::mean(std::vector{1.0, 2.0, 6.0}), OptD{3.0});
}

TEST(StatsMeanTest, SkipsNullopt) {
    const std::vector<OptD> v{2.0, std::nullopt, 4.0};
    EXPECT_EQ(stats::mean(v), OptD{3.0});
}

TEST(StatsMeanTest, EmptyAndAllNullAreNullopt) {
    EXPECT_EQ(stats::mean(std::vector<double>{}), std::nullopt);
    EXPECT_EQ(stats::mean(std::vector<OptI>{std::nullopt, std::nullopt}),
              std::nullopt);
}

TEST(StatsMeanTest, LargeIntsDoNotOverflowInt32) {
    const std::vector<int> v{2'000'000'000, 2'000'000'000};
    EXPECT_EQ(stats::mean(v), OptD{2'000'000'000.0});
}

TEST(StatsMeanTest, WorksOnSpan) {
    const std::vector<std::int64_t> v{10, 20, 30};
    EXPECT_EQ(stats::mean(std::span<const std::int64_t>(v)), OptD{20.0});
}

TEST(StatsMeanTest, WorksOnNonRandomAccessRange) {
    const std::list<double> l{1.0, 2.0, 3.0};
    EXPECT_EQ(stats::mean(l), OptD{2.0});
}

TEST(StatsMedianTest, OddCount) {
    EXPECT_EQ(stats::median(std::vector{5.0, 1.0, 3.0}), OptD{3.0});
}

TEST(StatsMedianTest, EvenCountAveragesMiddleTwo) {
    EXPECT_EQ(stats::median(std::vector{4.0, 1.0, 3.0, 2.0}), OptD{2.5});
}

TEST(StatsMedianTest, Ints) {
    EXPECT_EQ(stats::median(std::vector<std::int64_t>{7, 1, 4, 10}), OptD{5.5});
}

TEST(StatsMedianTest, Single) {
    EXPECT_EQ(stats::median(std::vector{42.0}), OptD{42.0});
}

TEST(StatsMedianTest, Duplicates) {
    EXPECT_EQ(stats::median(std::vector{2.0, 2.0, 2.0, 9.0}), OptD{2.0});
}

TEST(StatsMedianTest, Negatives) {
    EXPECT_EQ(stats::median(std::vector{-5.0, -1.0, -3.0, -2.0}), OptD{-2.5});
}

TEST(StatsMedianTest, SkipsNullopt) {
    const std::vector<OptD> v{std::nullopt, 9.0, 1.0, std::nullopt, 5.0};
    EXPECT_EQ(stats::median(v), OptD{5.0});
}

TEST(StatsMedianTest, DoesNotModifyInput) {
    const std::vector v{3.0, 1.0, 2.0};
    const auto copy = v;
    (void)stats::median(v);
    EXPECT_EQ(v, copy);
}

TEST(StatsMedianTest, EmptyAndAllNullAreNullopt) {
    EXPECT_EQ(stats::median(std::vector<double>{}), std::nullopt);
    EXPECT_EQ(stats::median(std::vector<OptD>{std::nullopt}), std::nullopt);
}

TEST(StatsVarianceTest, SampleByDefault) {
    const std::vector v{2.0, 4.0, 4.0, 4.0, 5.0, 5.0, 7.0, 9.0};
    ASSERT_TRUE(stats::variance(v).has_value());
    EXPECT_NEAR(*stats::variance(v), 32.0 / 7.0, 1e-12);
}

TEST(StatsVarianceTest, Population) {
    const std::vector v{2.0, 4.0, 4.0, 4.0, 5.0, 5.0, 7.0, 9.0};
    EXPECT_NEAR(*stats::variance(v, 0), 4.0, 1e-12);
}

TEST(StatsVarianceTest, Ints) {
    EXPECT_NEAR(*stats::variance(std::vector<std::int64_t>{1, 2, 3}), 1.0,
                1e-12);
}

TEST(StatsVarianceTest, ConstantIsZero) {
    EXPECT_NEAR(*stats::variance(std::vector{7.0, 7.0, 7.0}), 0.0, 1e-12);
}

TEST(StatsVarianceTest, SkipsNullopt) {
    const std::vector<OptI> v{1, std::nullopt, 2, 3, std::nullopt};
    EXPECT_NEAR(*stats::variance(v), 1.0, 1e-12);
}

TEST(StatsVarianceTest, NeedsMoreValuesThanDdof) {
    EXPECT_EQ(stats::variance(std::vector<double>{}), std::nullopt);
    EXPECT_EQ(stats::variance(std::vector{1.0}), std::nullopt);
    EXPECT_EQ(stats::variance(std::vector{1.0}, 0), OptD{0.0});
    EXPECT_EQ(stats::variance(std::vector<double>{}, 0), std::nullopt);
    EXPECT_EQ(stats::variance(std::vector{1.0, 2.0}, 2), std::nullopt);
}

TEST(StatsVarianceTest, StableForLargeOffset) {
    const std::vector v{1e9 + 4.0, 1e9 + 7.0, 1e9 + 13.0, 1e9 + 16.0};
    EXPECT_NEAR(*stats::variance(v), 30.0, 1e-6);
}

TEST(StatsStdDevTest, Sample) {
    const std::vector v{2.0, 4.0, 4.0, 4.0, 5.0, 5.0, 7.0, 9.0};
    EXPECT_NEAR(*stats::std_dev(v), 2.138089935299395, 1e-12);
}

TEST(StatsStdDevTest, Population) {
    const std::vector v{2.0, 4.0, 4.0, 4.0, 5.0, 5.0, 7.0, 9.0};
    EXPECT_NEAR(*stats::std_dev(v, 0), 2.0, 1e-12);
}

TEST(StatsStdDevTest, IsSqrtOfVariance) {
    const std::vector v{1.5, 3.0, 8.25, -2.0};
    EXPECT_NEAR(*stats::std_dev(v), std::sqrt(*stats::variance(v)), 1e-12);
}

TEST(StatsStdDevTest, NulloptWhenVarianceIs) {
    EXPECT_EQ(stats::std_dev(std::vector{1.0}), std::nullopt);
}

TEST(StatsMinMaxTest, Doubles) {
    const std::vector v{0.5, -2.25, 9.75};
    EXPECT_EQ(stats::min(v), OptD{-2.25});
    EXPECT_EQ(stats::max(v), OptD{9.75});
}

TEST(StatsMinMaxTest, KeepsElementType) {
    const std::vector<int> v{3, 1, 2};
    static_assert(std::is_same_v<decltype(stats::min(v)), std::optional<int>>);
    EXPECT_EQ(stats::min(v), std::optional{1});
    EXPECT_EQ(stats::max(v), std::optional{3});
}

TEST(StatsMinMaxTest, SkipsNullopt) {
    const std::vector<OptI> v{std::nullopt, -5, std::nullopt, -8};
    EXPECT_EQ(stats::min(v), OptI{-8});
    EXPECT_EQ(stats::max(v), OptI{-5});
}

TEST(StatsMinMaxTest, Strings) {
    const std::vector v{"pear"s, "apple"s, "zebra"s};
    EXPECT_EQ(stats::min(v), std::optional{"apple"s});
    EXPECT_EQ(stats::max(v), std::optional{"zebra"s});
}

TEST(StatsMinMaxTest, Int64Limits) {
    constexpr auto lo = std::numeric_limits<std::int64_t>::min();
    constexpr auto hi = std::numeric_limits<std::int64_t>::max();
    const std::vector<std::int64_t> v{0, hi, lo};
    EXPECT_EQ(stats::min(v), OptI{lo});
    EXPECT_EQ(stats::max(v), OptI{hi});
}

TEST(StatsMinMaxTest, EmptyAndAllNullAreNullopt) {
    EXPECT_EQ(stats::min(std::vector<double>{}), std::nullopt);
    EXPECT_EQ(stats::max(std::vector<OptD>{std::nullopt}), std::nullopt);
}

TEST(StatsColumnTest, ValuesSkipsNulls) {
    const IntCol c("x", std::vector<OptI>{1, std::nullopt, 3, std::nullopt});
    std::vector<std::int64_t> seen;
    for (const auto v : c.values()) seen.push_back(v);
    EXPECT_EQ(seen, (std::vector<std::int64_t>{1, 3}));
}

TEST(StatsColumnTest, ValuesOfBoolColumnAreBools) {
    const BoolCol c(
        "x", std::vector<std::optional<bool>>{true, std::nullopt, false});
    std::vector<bool> seen;
    for (const auto v : c.values()) {
        static_assert(std::is_same_v<std::remove_cvref_t<decltype(v)>, bool>);
        seen.push_back(v);
    }
    EXPECT_EQ(seen, (std::vector{true, false}));
}

TEST(StatsColumnTest, ValuesOfStringColumnDoNotCopy) {
    const StrCol c("x", std::vector{"a"s, "b"s});
    for (const auto& v : c.values()) {
        static_assert(std::is_same_v<decltype(v), const std::string&>);
    }
    EXPECT_EQ(&*c.values().begin(), &c.data()[0]);
}

TEST(StatsColumnTest, ValuesOfEmptyColumn) {
    const DblCol c("x");
    EXPECT_TRUE(std::ranges::empty(c.values()));
}

TEST(StatsColumnTest, AllFunctionsSkipNulls) {
    const DblCol c(
        "x", std::vector<OptD>{4.0, std::nullopt, 1.0, 3.0, std::nullopt, 2.0});
    EXPECT_EQ(stats::count(c), 4u);
    EXPECT_DOUBLE_EQ(stats::sum(c), 10.0);
    EXPECT_EQ(stats::mean(c), OptD{2.5});
    EXPECT_EQ(stats::median(c), OptD{2.5});
    EXPECT_NEAR(*stats::variance(c), 5.0 / 3.0, 1e-12);
    EXPECT_NEAR(*stats::variance(c, 0), 1.25, 1e-12);
    EXPECT_NEAR(*stats::std_dev(c), std::sqrt(5.0 / 3.0), 1e-12);
    EXPECT_EQ(stats::min(c), OptD{1.0});
    EXPECT_EQ(stats::max(c), OptD{4.0});
}

TEST(StatsColumnTest, IntColumnSumIsInt64) {
    const IntCol c("x", std::vector<std::int64_t>{1, 2, 3});
    static_assert(std::is_same_v<decltype(stats::sum(c)), std::int64_t>);
    EXPECT_EQ(stats::sum(c), 6);
}

TEST(StatsColumnTest, MinMaxOnStringAndBoolColumns) {
    const StrCol s("x", std::vector<std::optional<std::string>>{
                            "pear"s, std::nullopt, "apple"s});
    EXPECT_EQ(stats::min(s), std::optional{"apple"s});
    EXPECT_EQ(stats::max(s), std::optional{"pear"s});

    const BoolCol b("x", std::vector{true, true});
    EXPECT_EQ(stats::min(b), std::optional{true});
}

TEST(StatsColumnTest, NullStoredValueNeverLeaksIntoStats) {
    const IntCol c("x", std::vector<OptI>{5, std::nullopt, 8});
    EXPECT_EQ(stats::min(c), OptI{5});
    EXPECT_EQ(stats::median(c), OptD{6.5});
}

TEST(StatsColumnTest, AllNullColumn) {
    const DblCol c("x", std::vector<OptD>{std::nullopt, std::nullopt});
    EXPECT_EQ(stats::count(c), 0u);
    EXPECT_EQ(stats::sum(c), 0.0);
    EXPECT_EQ(stats::mean(c), std::nullopt);
    EXPECT_EQ(stats::median(c), std::nullopt);
    EXPECT_EQ(stats::variance(c), std::nullopt);
    EXPECT_EQ(stats::min(c), std::nullopt);
}

TEST(StatsColumnTest, MatchesColumnMethods) {
    const IntCol c("x", std::vector<OptI>{9, std::nullopt, 2, 7, 4});
    EXPECT_EQ(c.sum(), stats::sum(c));
    EXPECT_EQ(c.mean(), stats::mean(c));
    EXPECT_EQ(c.std(), stats::std_dev(c));
    EXPECT_EQ(c.min(), stats::min(c));
    EXPECT_EQ(c.max(), stats::max(c));
    EXPECT_EQ(c.count(), stats::count(c));
}

TEST(StatsSumTest, SmallUnsignedDoesNotWrap) {
    const std::vector<std::uint8_t> v{200, 100};
    EXPECT_EQ(stats::sum(v), 300);
    EXPECT_EQ(stats::mean(v), OptD{150.0});
}

TEST(StatsSumTest, OptionalIntSumsAsInt64) {
    const std::vector<std::optional<int>> v{2'000'000'000, std::nullopt,
                                            2'000'000'000};
    const auto s = stats::sum(v);
    static_assert(std::is_same_v<decltype(s), const std::int64_t>);
    EXPECT_EQ(s, 4'000'000'000LL);
}

TEST(StatsRangeTest, IotaView) {
    const auto r = std::views::iota(1, 101);
    EXPECT_EQ(stats::count(r), 100u);
    EXPECT_EQ(stats::sum(r), 5050);
    EXPECT_EQ(stats::mean(r), OptD{50.5});
    EXPECT_EQ(stats::median(r), OptD{50.5});
    EXPECT_EQ(stats::min(r), std::optional{1});
    EXPECT_EQ(stats::max(r), std::optional{100});
}

TEST(StatsRangeTest, SinglePassInputRange) {
    std::istringstream in("1 2 3 4");
    const auto var = stats::variance(std::views::istream<double>(in));
    ASSERT_TRUE(var.has_value());
    EXPECT_NEAR(*var, 5.0 / 3.0, 1e-12);
}

TEST(StatsRangeTest, SinglePassMeanAndCount) {
    std::istringstream a("10 20 30");
    EXPECT_EQ(stats::mean(std::views::istream<int>(a)), OptD{20.0});
    std::istringstream b("1 2 3 4 5");
    EXPECT_EQ(stats::count(std::views::istream<int>(b)), 5u);
}

TEST(StatsRangeTest, TransformViewOfOptionals) {
    const std::vector<int> raw{1, -1, 3, -1, 5};
    const auto r = raw | std::views::transform([](int x) -> std::optional<int> {
                       if (x < 0) return std::nullopt;
                       return x;
                   });
    EXPECT_EQ(stats::count(r), 3u);
    EXPECT_EQ(stats::sum(r), 9);
    EXPECT_EQ(stats::median(r), OptD{3.0});
}

TEST(StatsRangeTest, FilterView) {
    const std::vector v{1, 2, 3, 4, 5, 6};
    auto evens = v | std::views::filter([](int x) { return x % 2 == 0; });
    EXPECT_EQ(stats::count(evens), 3u);
    EXPECT_EQ(stats::mean(evens), OptD{4.0});
}

TEST(StatsRangeTest, ListOfStrings) {
    const std::list<std::string> l{"m", "a", "z"};
    EXPECT_EQ(stats::min(l), std::optional{"a"s});
    EXPECT_EQ(stats::max(l), std::optional{"z"s});
}

TEST(StatsMeanTest, InfinityPropagates) {
    const std::vector v{1.0, std::numeric_limits<double>::infinity()};
    EXPECT_EQ(stats::mean(v), OptD{std::numeric_limits<double>::infinity()});
}

TEST(StatsMeanTest, CancellingInt64Extremes) {
    constexpr auto hi = std::numeric_limits<std::int64_t>::max();
    EXPECT_EQ(stats::mean(std::vector<std::int64_t>{hi, -hi}), OptD{0.0});
}

TEST(StatsMedianTest, MatchesSortReferenceOnRandomData) {
    std::mt19937 gen(12345);
    std::uniform_real_distribution<double> dist(-1000.0, 1000.0);
    for (const std::size_t n : {1u, 2u, 3u, 10u, 101u, 1000u}) {
        std::vector<double> v(n);
        for (auto& x : v) x = dist(gen);
        auto sorted = v;
        std::ranges::sort(sorted);
        const double expected = n % 2 == 1
                                    ? sorted[n / 2]
                                    : (sorted[n / 2 - 1] + sorted[n / 2]) / 2.0;
        EXPECT_EQ(stats::median(v), OptD{expected}) << "n=" << n;
    }
}

TEST(StatsMedianTest, AlreadySortedAndReversed) {
    std::vector<double> v(100);
    std::iota(v.begin(), v.end(), 1.0);
    EXPECT_EQ(stats::median(v), OptD{50.5});
    std::ranges::reverse(v);
    EXPECT_EQ(stats::median(v), OptD{50.5});
}

TEST(StatsVarianceTest, MatchesTwoPassReferenceOnRandomData) {
    std::mt19937 gen(777);
    std::normal_distribution<double> dist(50.0, 10.0);
    std::vector<double> v(5000);
    for (auto& x : v) x = dist(gen);
    double m = 0.0;
    for (const double x : v) m += x;
    m /= static_cast<double>(v.size());
    double acc = 0.0;
    for (const double x : v) acc += (x - m) * (x - m);
    EXPECT_NEAR(*stats::variance(v), acc / static_cast<double>(v.size() - 1),
                1e-9);
    EXPECT_NEAR(*stats::variance(v, 0), acc / static_cast<double>(v.size()),
                1e-9);
}

TEST(StatsVarianceTest, NegativeValues) {
    EXPECT_NEAR(*stats::variance(std::vector{-1.0, -2.0, -3.0}), 1.0, 1e-12);
}

TEST(StatsStdDevTest, PopulationOfSingleValueIsZero) {
    EXPECT_EQ(stats::std_dev(std::vector{5.0}, 0), OptD{0.0});
}

TEST(StatsMinMaxTest, EqualStringsReturnThatValue) {
    const std::vector v{"same"s, "same"s};
    EXPECT_EQ(stats::min(v), std::optional{"same"s});
    EXPECT_EQ(stats::max(v), std::optional{"same"s});
}

TEST(StatsColumnTest, SingleValueColumn) {
    const DblCol c("x", std::vector<OptD>{std::nullopt, 4.0});
    EXPECT_EQ(stats::variance(c), std::nullopt);
    EXPECT_EQ(stats::variance(c, 0), OptD{0.0});
    EXPECT_EQ(stats::median(c), OptD{4.0});
}

TEST(StatsColumnTest, IntColumnMedianEvenCount) {
    const IntCol c("x", std::vector<OptI>{10, std::nullopt, 1, 4, 3});
    EXPECT_EQ(stats::median(c), OptD{3.5});
}

TEST(StatsColumnTest, StatsDoNotModifyColumn) {
    const IntCol c("x", std::vector<OptI>{3, 1, std::nullopt, 2});
    (void)stats::median(c);
    EXPECT_EQ(c[0], OptI{3});
    EXPECT_EQ(c[1], OptI{1});
    EXPECT_TRUE(c.is_null(2));
    EXPECT_EQ(c[3], OptI{2});
}

TEST(StatsOverflowTest, SumPastInt64MaxThrows) {
    constexpr auto hi = std::numeric_limits<std::int64_t>::max();
    EXPECT_THROW((void)stats::sum(std::vector<std::int64_t>{hi, 1}),
                 std::overflow_error);
}

TEST(StatsOverflowTest, SumPastInt64MinThrows) {
    constexpr auto lo = std::numeric_limits<std::int64_t>::min();
    EXPECT_THROW((void)stats::sum(std::vector<std::int64_t>{lo, -1}),
                 std::overflow_error);
}

TEST(StatsOverflowTest, SumExactlyAtLimitsIsFine) {
    constexpr auto hi = std::numeric_limits<std::int64_t>::max();
    constexpr auto lo = std::numeric_limits<std::int64_t>::min();
    EXPECT_EQ(stats::sum(std::vector<std::int64_t>{hi - 1, 1}), hi);
    EXPECT_EQ(stats::sum(std::vector<std::int64_t>{lo + 1, -1}), lo);
    EXPECT_EQ(stats::sum(std::vector<std::int64_t>{hi, lo}), -1);
}

TEST(StatsOverflowTest, NullsAreSkippedBeforeOverflowCheck) {
    constexpr auto hi = std::numeric_limits<std::int64_t>::max();
    EXPECT_EQ(stats::sum(std::vector<OptI>{hi, std::nullopt}), hi);
}

TEST(StatsOverflowTest, LargeUnsignedThrows) {
    constexpr auto big = std::numeric_limits<std::uint64_t>::max();
    EXPECT_THROW((void)stats::sum(std::vector<std::uint64_t>{big}),
                 std::overflow_error);
    constexpr auto just_over =
        static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()) +
        1;
    EXPECT_THROW((void)stats::sum(std::vector<std::uint64_t>{just_over}),
                 std::overflow_error);
}

TEST(StatsOverflowTest, UnsignedThatFitsIsFine) {
    constexpr auto fits =
        static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());
    EXPECT_EQ(stats::sum(std::vector<std::uint64_t>{fits}),
              std::numeric_limits<std::int64_t>::max());
    EXPECT_EQ(
        stats::sum(std::vector<std::uint32_t>{4'000'000'000u, 4'000'000'000u}),
        8'000'000'000LL);
}

TEST(StatsOverflowTest, MeanNeverOverflows) {
    constexpr auto hi = std::numeric_limits<std::int64_t>::max();
    constexpr auto lo = std::numeric_limits<std::int64_t>::min();
    EXPECT_DOUBLE_EQ(*stats::mean(std::vector<std::int64_t>{hi, hi}),
                     static_cast<double>(hi));
    EXPECT_DOUBLE_EQ(*stats::mean(std::vector<std::int64_t>{lo, lo, lo}),
                     static_cast<double>(lo));
}

TEST(StatsOverflowTest, MeanOfLargeUnsigned) {
    constexpr auto big = std::numeric_limits<std::uint64_t>::max();
    EXPECT_DOUBLE_EQ(*stats::mean(std::vector<std::uint64_t>{big, big}),
                     static_cast<double>(big));
}

TEST(StatsOverflowTest, MeanStaysExactBeforeOverflow) {
    constexpr std::int64_t big = (std::int64_t{1} << 53) + 1;
    EXPECT_EQ(stats::mean(std::vector<std::int64_t>{big, big}),
              OptD{static_cast<double>(big)});
    EXPECT_EQ(stats::mean(std::vector<std::int64_t>{big, -big, 3}), OptD{1.0});
}

TEST(StatsOverflowTest, MeanContinuesAfterOverflow) {
    constexpr auto hi = std::numeric_limits<std::int64_t>::max();
    const std::vector<std::int64_t> v{hi, hi, -hi, -hi};
    ASSERT_TRUE(stats::mean(v).has_value());
    EXPECT_NEAR(*stats::mean(v), 0.0, 1e4);
}

TEST(StatsOverflowTest, VarianceAndMedianOfExtremeInts) {
    constexpr auto hi = std::numeric_limits<std::int64_t>::max();
    constexpr auto lo = std::numeric_limits<std::int64_t>::min();
    const std::vector<std::int64_t> v{hi, lo};
    EXPECT_TRUE(std::isfinite(*stats::variance(v)));
    EXPECT_TRUE(std::isfinite(*stats::std_dev(v)));
    EXPECT_NEAR(*stats::median(v), 0.0, 1e4);
    EXPECT_DOUBLE_EQ(*stats::median(std::vector<std::int64_t>{hi, hi}),
                     static_cast<double>(hi));
}

TEST(StatsOverflowTest, MedianOfHugeDoublesDoesNotOverflow) {
    constexpr auto max = std::numeric_limits<double>::max();
    EXPECT_EQ(stats::median(std::vector{max, max}), OptD{max});
    EXPECT_EQ(stats::median(std::vector{-max, max}), OptD{0.0});
}

TEST(StatsOverflowTest, DoubleSumOverflowIsInfinity) {
    constexpr auto max = std::numeric_limits<double>::max();
    EXPECT_EQ(stats::sum(std::vector{max, max}),
              std::numeric_limits<double>::infinity());
}

TEST(StatsOverflowTest, ColumnSumThrowsAndMeanDoesNot) {
    constexpr auto hi = std::numeric_limits<std::int64_t>::max();
    const IntCol c("x", std::vector<std::int64_t>{hi, 1});
    EXPECT_THROW((void)c.sum(), std::overflow_error);
    EXPECT_THROW((void)stats::sum(c), std::overflow_error);
    EXPECT_TRUE(c.mean().has_value());
    EXPECT_TRUE(c.std().has_value());
}

TEST(StatsQuantileTest, LinearInterpolation) {
    const std::vector v{1.0, 2.0, 3.0, 4.0};
    EXPECT_EQ(stats::quantile(v, 0.25), OptD{1.75});
    EXPECT_EQ(stats::quantile(v, 0.5), OptD{2.5});
    EXPECT_EQ(stats::quantile(v, 0.75), OptD{3.25});
    EXPECT_DOUBLE_EQ(*stats::quantile(std::vector{1.0, 2.0}, 0.1), 1.1);
    EXPECT_DOUBLE_EQ(*stats::quantile(std::vector{7, 1, 3, 5, 9}, 0.9), 8.2);
}

TEST(StatsQuantileTest, EndpointsAreMinAndMax) {
    const std::vector<std::int64_t> v{5, -3, 9, 0};
    EXPECT_EQ(stats::quantile(v, 0.0), OptD{-3.0});
    EXPECT_EQ(stats::quantile(v, 1.0), OptD{9.0});
}

TEST(StatsQuantileTest, SingleValue) {
    for (const double q : {0.0, 0.3, 0.5, 1.0}) {
        EXPECT_EQ(stats::quantile(std::vector{10.0}, q), OptD{10.0}) << q;
    }
}

TEST(StatsQuantileTest, SkipsNulls) {
    const std::vector<OptD> v{std::nullopt, 4.0, 1.0, std::nullopt, 3.0, 2.0};
    EXPECT_EQ(stats::quantile(v, 0.25), OptD{1.75});
}

TEST(StatsQuantileTest, EmptyAndAllNullAreNullopt) {
    EXPECT_EQ(stats::quantile(std::vector<double>{}, 0.5), std::nullopt);
    EXPECT_EQ(stats::quantile(std::vector<OptI>{std::nullopt}, 0.5),
              std::nullopt);
}

TEST(StatsQuantileTest, InvalidQThrows) {
    const std::vector v{1.0, 2.0};
    EXPECT_THROW((void)stats::quantile(v, -0.01), std::invalid_argument);
    EXPECT_THROW((void)stats::quantile(v, 1.01), std::invalid_argument);
    EXPECT_THROW(
        (void)stats::quantile(v, std::numeric_limits<double>::quiet_NaN()),
        std::invalid_argument);
}

TEST(StatsQuantileTest, InvalidQThrowsEvenWhenEmpty) {
    EXPECT_THROW((void)stats::quantile(std::vector<double>{}, 2.0),
                 std::invalid_argument);
}

TEST(StatsQuantileTest, DoesNotModifyInput) {
    const std::vector v{3.0, 1.0, 2.0};
    const auto copy = v;
    (void)stats::quantile(v, 0.3);
    EXPECT_EQ(v, copy);
}

TEST(StatsQuantileTest, HalfEqualsMedian) {
    std::mt19937 gen(31);
    std::uniform_real_distribution<double> dist(-50.0, 50.0);
    for (const std::size_t n : {1u, 2u, 7u, 64u, 501u}) {
        std::vector<double> v(n);
        for (auto& x : v) x = dist(gen);
        EXPECT_DOUBLE_EQ(*stats::quantile(v, 0.5), *stats::median(v))
            << "n=" << n;
    }
}

TEST(StatsQuantileTest, MatchesSortReferenceOnRandomData) {
    std::mt19937 gen(8);
    std::uniform_int_distribution<int> dist(-1000, 1000);
    for (const std::size_t n : {1u, 2u, 5u, 100u, 999u}) {
        std::vector<int> v(n);
        for (auto& x : v) x = dist(gen);
        auto sorted = v;
        std::ranges::sort(sorted);
        for (const double q : {0.0, 0.1, 0.25, 0.5, 0.75, 0.9, 1.0}) {
            const double h = static_cast<double>(n - 1) * q;
            const auto lo = static_cast<std::size_t>(h);
            const double expected =
                lo + 1 < n ? sorted[lo] + (h - static_cast<double>(lo)) *
                                              (sorted[lo + 1] - sorted[lo])
                           : sorted[lo];
            EXPECT_NEAR(*stats::quantile(v, q), expected, 1e-9)
                << "n=" << n << " q=" << q;
        }
    }
}

TEST(StatsQuantileTest, HugeDoublesStayFinite) {
    constexpr auto max = std::numeric_limits<double>::max();
    const std::vector v{-max, max};
    EXPECT_EQ(stats::quantile(v, 0.5), OptD{0.0});
    EXPECT_TRUE(std::isfinite(*stats::quantile(v, 0.25)));
}

TEST(StatsQuantileTest, ColumnOverloadSkipsNulls) {
    const IntCol c("x", std::vector<OptI>{10, std::nullopt, 20, 30, 40});
    EXPECT_EQ(stats::quantile(c, 0.5), OptD{25.0});
    EXPECT_EQ(stats::quantile(c, 1.0), OptD{40.0});
}

template <typename R>
concept CanQuantile = requires(const R& r) { stats::quantile(r, 0.5); };

TEST(StatsQuantileTest, OnlyNumeric) {
    static_assert(CanQuantile<std::vector<double>>);
    static_assert(CanQuantile<IntCol>);
    static_assert(!CanQuantile<std::vector<std::string>>);
    static_assert(!CanQuantile<StrCol>);
    static_assert(!CanQuantile<BoolCol>);
}

TEST(StatsInt128SumTest, SmallValues) {
    CSVReader::stats::detail::Int128Sum s;
    s.add(5);
    s.add(-7);
    s.add(std::uint8_t{200});
    EXPECT_TRUE(s.fits_int64());
    EXPECT_EQ(s.to_int64(), 198);
    EXPECT_EQ(s.to_double(), 198.0);
}

TEST(StatsInt128SumTest, GoesPastInt64AndComesBack) {
    constexpr auto hi = std::numeric_limits<std::int64_t>::max();
    CSVReader::stats::detail::Int128Sum s;
    s.add(hi);
    s.add(hi);
    EXPECT_FALSE(s.fits_int64());
    EXPECT_DOUBLE_EQ(s.to_double(), 2.0 * static_cast<double>(hi));
    s.add(-hi);
    EXPECT_TRUE(s.fits_int64());
    EXPECT_EQ(s.to_int64(), hi);
}

TEST(StatsInt128SumTest, NegativeBeyondInt64) {
    constexpr auto lo = std::numeric_limits<std::int64_t>::min();
    CSVReader::stats::detail::Int128Sum s;
    s.add(lo);
    s.add(lo);
    s.add(lo);
    EXPECT_FALSE(s.fits_int64());
    EXPECT_DOUBLE_EQ(s.to_double(), 3.0 * static_cast<double>(lo));
}

TEST(StatsInt128SumTest, UnsignedMax) {
    constexpr auto big = std::numeric_limits<std::uint64_t>::max();
    CSVReader::stats::detail::Int128Sum s;
    s.add(big);
    EXPECT_FALSE(s.fits_int64());
    s.add(big);
    EXPECT_DOUBLE_EQ(s.to_double(), 2.0 * static_cast<double>(big));
}

TEST(StatsInt128SumTest, ExactlyAtLimits) {
    constexpr auto hi = std::numeric_limits<std::int64_t>::max();
    constexpr auto lo = std::numeric_limits<std::int64_t>::min();
    CSVReader::stats::detail::Int128Sum a;
    a.add(hi);
    EXPECT_TRUE(a.fits_int64());
    a.add(1);
    EXPECT_FALSE(a.fits_int64());
    CSVReader::stats::detail::Int128Sum b;
    b.add(lo);
    EXPECT_TRUE(b.fits_int64());
    EXPECT_EQ(b.to_int64(), lo);
    b.add(-1);
    EXPECT_FALSE(b.fits_int64());
}

TEST(StatsInt128SumTest, UsableAtCompileTime) {
    constexpr auto total = [] {
        CSVReader::stats::detail::Int128Sum s;
        s.add(std::numeric_limits<std::int64_t>::max());
        s.add(1);
        s.add(-2);
        return s.to_int64();
    }();
    static_assert(total == std::numeric_limits<std::int64_t>::max() - 1);
}

TEST(StatsOverflowTest, SumIsOrderIndependent) {
    constexpr auto hi = std::numeric_limits<std::int64_t>::max();
    constexpr auto lo = std::numeric_limits<std::int64_t>::min();
    EXPECT_EQ(stats::sum(std::vector<std::int64_t>{hi, 1, -1}), hi);
    EXPECT_EQ(stats::sum(std::vector<std::int64_t>{1, hi, -1}), hi);
    EXPECT_EQ(stats::sum(std::vector<std::int64_t>{lo, -1, 1}), lo);
    EXPECT_EQ(stats::sum(std::vector<std::int64_t>{hi, hi, -hi, -hi}), 0);
    EXPECT_EQ(stats::sum(std::vector<std::int64_t>{hi, hi, lo, lo}), -2);
    EXPECT_EQ(stats::sum(std::vector<std::int64_t>{hi, hi, -hi}), hi);
}

TEST(StatsOverflowTest, EveryOrderGivesTheSameOutcome) {
    constexpr auto hi = std::numeric_limits<std::int64_t>::max();
    constexpr auto lo = std::numeric_limits<std::int64_t>::min();
    const std::vector<std::vector<std::int64_t>> cases{
        {hi, 1, -1, 5},      {lo, -1, 1, -5},     {hi, hi, lo, lo, 3},
        {hi, hi, lo, 7, -9}, {lo, lo, hi, -1, 2}, {hi, 1, 1, -1, -1},
        {hi, hi, hi, 1, 1},
    };
    for (auto v : cases) {
        std::ranges::sort(v);
        std::optional<std::int64_t> first;
        bool first_threw = false;
        bool seeded = false;
        do {
            std::optional<std::int64_t> got;
            bool threw = false;
            try {
                got = stats::sum(v);
            } catch (const std::overflow_error&) {
                threw = true;
            }
            if (!seeded) {
                first = got;
                first_threw = threw;
                seeded = true;
            }
            EXPECT_EQ(threw, first_threw);
            EXPECT_EQ(got, first);
        } while (std::ranges::next_permutation(v).found);
    }
}

#ifdef __SIZEOF_INT128__
TEST(StatsOverflowTest, MatchesBuiltinInt128OnRandomExtremes) {
    std::mt19937_64 gen(2024);
    const std::array<std::int64_t, 6> pool{
        std::numeric_limits<std::int64_t>::max(),
        std::numeric_limits<std::int64_t>::min(),
        std::numeric_limits<std::int64_t>::max() / 2,
        -(std::numeric_limits<std::int64_t>::max() / 2),
        1,
        -1};
    for (int round = 0; round < 3000; ++round) {
        std::vector<std::int64_t> v(1 + gen() % 9);
        for (auto& x : v) x = pool[gen() % pool.size()];
        __extension__ __int128 exact = 0;
        for (const auto x : v) exact += x;
        const bool fits = exact >= std::numeric_limits<std::int64_t>::min() &&
                          exact <= std::numeric_limits<std::int64_t>::max();
        if (fits) {
            EXPECT_EQ(stats::sum(v), static_cast<std::int64_t>(exact));
        } else {
            EXPECT_THROW((void)stats::sum(v), std::overflow_error);
        }
        EXPECT_DOUBLE_EQ(*stats::mean(v), static_cast<double>(exact) /
                                              static_cast<double>(v.size()));
    }
}
#endif

TEST(StatsOverflowTest, MeanIsExactUntilTheFinalDivision) {
    constexpr auto hi = std::numeric_limits<std::int64_t>::max();
    EXPECT_EQ(stats::mean(std::vector<std::int64_t>{hi, hi, -hi, -hi}),
              OptD{0.0});
    EXPECT_EQ(stats::mean(std::vector<std::int64_t>{hi, 1, -1, -hi}),
              OptD{0.0});
    EXPECT_DOUBLE_EQ(*stats::mean(std::vector<std::int64_t>{hi, hi, hi}),
                     static_cast<double>(hi));
}

TEST(StatsOverflowTest, ColumnSumIsOrderIndependent) {
    constexpr auto hi = std::numeric_limits<std::int64_t>::max();
    const IntCol c("x", std::vector<OptI>{hi, std::nullopt, 1, -1});
    EXPECT_EQ(c.sum(), hi);
    EXPECT_EQ(stats::sum(c), hi);
}
