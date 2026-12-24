#include <gtest/gtest.h>

#include <expected>
#include <functional>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "TestHelpers.hpp"
#include "csvreader/parser.hpp"
#include "csvreader/row.hpp"

TEST(RowViewTest, TypesAccessByIndex) {
    CSVReader::CSVParser<','> parser(dataFile("housing.csv"));

    auto raw = parser.read_row();
    ASSERT_TRUE(raw.has_value());

    CSVReader::CSVRow& r = *raw;

    CSVReader::RowView rv(std::span<const std::string_view>(
                              r.raw_fields().data(), r.raw_fields().size()),
                          &parser.headers());

    auto price = rv.get<int>(0);
    ASSERT_TRUE(price.has_value());
    EXPECT_EQ(*price, 13300000);

    auto area = rv.get<int>(1);
    ASSERT_TRUE(area.has_value());
    EXPECT_EQ(*area, 7420);

    auto invalid = rv.get<int>(20);
    ASSERT_FALSE(invalid.has_value());
}

TEST(RowViewTest, TypedAccessByName) {
    CSVReader::CSVParser<','> parser(dataFile("housing.csv"));

    auto raw = parser.read_row();
    ASSERT_TRUE(raw.has_value());

    CSVReader::CSVRow& r = *raw;

    CSVReader::RowView rv(std::span<const std::string_view>(
                              r.raw_fields().data(), r.raw_fields().size()),
                          &parser.headers());

    auto price = rv.get_by_name<int>("price");
    ASSERT_TRUE(price.has_value());
    EXPECT_EQ(*price, 13300000);

    auto furnish = rv.get_by_name<std::string>("furnishingstatus");
    ASSERT_TRUE(furnish.has_value());
    EXPECT_EQ(*furnish, "furnished");

    auto invalid = rv.get_by_name<int>("nonexistent");
    ASSERT_FALSE(invalid.has_value());
}

TEST(RowViewTest, ColumnSelectorPredicates) {
    CSVReader::CSVParser<','> parser(dataFile("housing.csv"));
    auto raw = parser.read_row();
    ASSERT_TRUE(raw.has_value());

    CSVReader::CSVRow& r = *raw;
    CSVReader::RowView rv(r.raw_fields(), &parser.headers());

    auto p1 = CSVReader::col("price").cmp_gt(12000000);
    auto p2 = CSVReader::col("mainroad").cmp_eq(std::string("yes"));

    EXPECT_TRUE(p1(rv));
    EXPECT_TRUE(p2(rv));

    auto combined = p1 && p2;
    EXPECT_TRUE(combined(rv));

    auto negated = !p1;
    EXPECT_FALSE(negated(rv));

    auto price = rv.get_by_name_ct<int, CSVReader::fixed_string<5>("price")>();
    ASSERT_TRUE(price.has_value());
    EXPECT_EQ(*price, 13300000);
}

TEST(RowViewTest, CompileTimeColumnLookup) {
    CSVReader::CSVParser<','> parser(dataFile("housing.csv"));

    auto raw = parser.read_row();
    ASSERT_TRUE(raw.has_value());

    CSVReader::CSVRow& r = *raw;
    CSVReader::RowView rv(r.raw_fields(), &parser.headers());

    auto p1 = CSVReader::col("price").cmp_gt(12000000);
    auto p2 = CSVReader::col("mainroad").cmp_eq(std::string("yes"));
    auto p3 = CSVReader::col("bedrooms").cmp_lt(5);

    EXPECT_TRUE(p1(rv));
    EXPECT_TRUE(p2(rv));
    EXPECT_TRUE(p3(rv));

    auto combined = p1 && p2 && p3;
    EXPECT_TRUE(combined(rv));

    auto negated = !p1;
    EXPECT_FALSE(negated(rv));

    auto or_pred = CSVReader::col("price").cmp_lt(1000000) ||
                   CSVReader::col("bedrooms").cmp_eq(4);
    EXPECT_TRUE(or_pred(rv));
}

TEST(RowViewTest, AllFieldsAccess) {
    CSVReader::CSVParser<','> parser(dataFile("housing.csv"));
    auto raw = parser.read_row();
    ASSERT_TRUE(raw.has_value());

    CSVReader::CSVRow& r = *raw;
    CSVReader::RowView rv(r.raw_fields(), &parser.headers());

    EXPECT_EQ(rv.size(), 13);
    EXPECT_EQ(rv.raw(0), "13300000");
    EXPECT_EQ(rv.raw(5), "yes");
    EXPECT_EQ(rv.raw(12), "furnished");
}

TEST(RowViewTest, OutOfBoundsAccess) {
    CSVReader::CSVParser<','> parser(dataFile("housing.csv"));
    auto raw = parser.read_row();
    ASSERT_TRUE(raw.has_value());

    CSVReader::CSVRow& r = *raw;
    CSVReader::RowView rv(r.raw_fields(), &parser.headers());

    auto val = rv.get<int>(20);
    EXPECT_FALSE(val.has_value());

    auto val_by_name = rv.get_by_name<int>("nonexistent");
    EXPECT_FALSE(val_by_name.has_value());
}

TEST(RowViewTest, TypedAccess) {
    CSVReader::CSVParser<','> parser(dataFile("housing.csv"));
    auto raw = parser.read_row();
    ASSERT_TRUE(raw.has_value());

    CSVReader::CSVRow& r = *raw;
    CSVReader::RowView rv(r.raw_fields(), &parser.headers());

    auto price = rv.get<int>(0);
    ASSERT_TRUE(price.has_value());
    EXPECT_EQ(*price, 13300000);

    auto area = rv.get<int>(1);
    ASSERT_TRUE(area.has_value());
    EXPECT_EQ(*area, 7420);

    auto furnishing = rv.get<std::string>(12);
    ASSERT_TRUE(furnishing.has_value());
    EXPECT_EQ(*furnishing, "furnished");
}

TEST(RowViewTest, NameBasedAccess) {
    CSVReader::CSVParser<','> parser(dataFile("housing.csv"));
    auto raw = parser.read_row();
    ASSERT_TRUE(raw.has_value());

    CSVReader::CSVRow& r = *raw;
    CSVReader::RowView rv(r.raw_fields(), &parser.headers());

    auto price = rv.get_by_name<int>("price");
    ASSERT_TRUE(price.has_value());
    EXPECT_EQ(*price, 13300000);

    auto furnish = rv.get_by_name<std::string>("furnishingstatus");
    ASSERT_TRUE(furnish.has_value());
    EXPECT_EQ(*furnish, "furnished");

    auto invalid = rv.get_by_name<int>("nonexistent");
    EXPECT_FALSE(invalid.has_value());
}

TEST(RowViewTest, IterateAllRowsAndCheckValues) {
    CSVReader::CSVParser<','> parser(dataFile("housing.csv"));
    int count = 0;

    while (auto row_opt = parser.read_row()) {
        CSVReader::CSVRow& r = *row_opt;
        CSVReader::RowView rv(r.raw_fields(), &parser.headers());

        EXPECT_EQ(rv.size(), 13);

        auto price = rv.get<int>(0);
        auto area = rv.get<int>(1);
        auto bedrooms = rv.get<int>(2);

        ASSERT_TRUE(price.has_value());
        ASSERT_TRUE(area.has_value());
        ASSERT_TRUE(bedrooms.has_value());

        EXPECT_GT(*price, 0);
        EXPECT_GT(*area, 0);
        EXPECT_GE(*bedrooms, 0);

        count++;
    }

    EXPECT_EQ(count, 545);
}

TEST(RowViewTest, FloatingPointAccess) {
    CSVReader::CSVParser<','> parser(dataFile("housing.csv"));
    auto raw = parser.read_row();
    ASSERT_TRUE(raw.has_value());

    CSVReader::CSVRow& r = *raw;
    CSVReader::RowView rv(r.raw_fields(), &parser.headers());

    auto price_double = rv.get<double>(0);
    ASSERT_TRUE(price_double.has_value());
    EXPECT_DOUBLE_EQ(*price_double, 13300000.0);

    auto area_float = rv.get<float>(1);
    ASSERT_TRUE(area_float.has_value());
    EXPECT_FLOAT_EQ(*area_float, 7420.0f);

    auto price_by_name = rv.get_by_name<double>("price");
    ASSERT_TRUE(price_by_name.has_value());
    EXPECT_DOUBLE_EQ(*price_by_name, 13300000.0);
}

TEST(RowViewTest, TryGetMethod) {
    CSVReader::CSVParser<','> parser(dataFile("housing.csv"));
    auto raw = parser.read_row();
    ASSERT_TRUE(raw.has_value());

    CSVReader::CSVRow& r = *raw;
    CSVReader::RowView rv(r.raw_fields(), &parser.headers());

    auto val = rv.try_get<int>(0);
    ASSERT_TRUE(val.has_value());
    EXPECT_EQ(*val, 13300000);

    auto invalid = rv.try_get<int>(999);
    EXPECT_FALSE(invalid.has_value());

    auto invalid_type = rv.try_get<int>(12);
    EXPECT_FALSE(invalid_type.has_value());
}

TEST(RowViewTest, AsMethodAlias) {
    CSVReader::CSVParser<','> parser(dataFile("housing.csv"));
    auto raw = parser.read_row();
    ASSERT_TRUE(raw.has_value());

    CSVReader::CSVRow& r = *raw;
    CSVReader::RowView rv(r.raw_fields(), &parser.headers());

    auto price_as = rv.as<int>(0);
    auto price_get = rv.get<int>(0);

    ASSERT_TRUE(price_as.has_value());
    ASSERT_TRUE(price_get.has_value());
    EXPECT_EQ(*price_as, *price_get);
}

TEST(RowViewTest, CompileTimeIndexAccess) {
    CSVReader::CSVParser<','> parser(dataFile("housing.csv"));
    auto raw = parser.read_row();
    ASSERT_TRUE(raw.has_value());

    CSVReader::CSVRow& r = *raw;
    CSVReader::RowView rv(r.raw_fields(), &parser.headers());

    auto price = rv.get<0, int>();
    ASSERT_TRUE(price.has_value());
    EXPECT_EQ(*price, 13300000);

    auto area = rv.get<1, int>();
    ASSERT_TRUE(area.has_value());
    EXPECT_EQ(*area, 7420);

    auto invalid = rv.get<20, int>();
    EXPECT_FALSE(invalid.has_value());
}

TEST(RowViewTest, IndexOfName) {
    CSVReader::CSVParser<','> parser(dataFile("housing.csv"));
    auto raw = parser.read_row();
    ASSERT_TRUE(raw.has_value());

    CSVReader::CSVRow& r = *raw;
    CSVReader::RowView rv(r.raw_fields(), &parser.headers());

    auto idx = rv.index_of_name("price");
    ASSERT_TRUE(idx.has_value());
    EXPECT_EQ(*idx, 0);

    auto idx2 = rv.index_of_name("furnishingstatus");
    ASSERT_TRUE(idx2.has_value());
    EXPECT_EQ(*idx2, 12);

    auto invalid = rv.index_of_name("nonexistent");
    EXPECT_FALSE(invalid.has_value());
}

TEST(RowViewTest, ColumnSelectorByIndex) {
    CSVReader::CSVParser<','> parser(dataFile("housing.csv"));
    auto raw = parser.read_row();
    ASSERT_TRUE(raw.has_value());

    CSVReader::CSVRow& r = *raw;
    CSVReader::RowView rv(r.raw_fields(), &parser.headers());

    auto pred = CSVReader::col_idx(0).cmp_gt(12000000);
    EXPECT_TRUE(pred(rv));

    auto pred2 = CSVReader::col_idx(2).cmp_eq(4);
    EXPECT_TRUE(pred2(rv));

    auto pred3 = CSVReader::col_idx(1).cmp_lt(5000);
    EXPECT_FALSE(pred3(rv));
}

TEST(RowViewTest, CompileTimeColumnSelector) {
    CSVReader::CSVParser<','> parser(dataFile("housing.csv"));
    auto raw = parser.read_row();
    ASSERT_TRUE(raw.has_value());

    CSVReader::CSVRow& r = *raw;
    CSVReader::RowView rv(r.raw_fields(), &parser.headers());

    auto pred = CSVReader::col_ct<CSVReader::fixed_string<5>("price")>().cmp_gt(
        12000000);
    EXPECT_TRUE(pred(rv));

    auto pred2 =
        CSVReader::col_ct<CSVReader::fixed_string<8>("bedrooms")>().cmp_eq(4);
    EXPECT_TRUE(pred2(rv));
}

TEST(RowViewTest, AllComparisonOperators) {
    CSVReader::CSVParser<','> parser(dataFile("housing.csv"));
    auto raw = parser.read_row();
    ASSERT_TRUE(raw.has_value());

    CSVReader::CSVRow& r = *raw;
    CSVReader::RowView rv(r.raw_fields(), &parser.headers());

    auto ne = CSVReader::col("bedrooms").cmp_ne(5);
    EXPECT_TRUE(ne(rv));

    auto ne_false = CSVReader::col("bedrooms").cmp_ne(4);
    EXPECT_FALSE(ne_false(rv));

    auto le = CSVReader::col("price").cmp_le(20000000);
    EXPECT_TRUE(le(rv));

    auto le_equal = CSVReader::col("price").cmp_le(13300000);
    EXPECT_TRUE(le_equal(rv));

    auto ge = CSVReader::col("area").cmp_ge(7000);
    EXPECT_TRUE(ge(rv));

    auto ge_equal = CSVReader::col("area").cmp_ge(7420);
    EXPECT_TRUE(ge_equal(rv));

    auto str_eq = CSVReader::col("mainroad").cmp_eq(std::string("yes"));
    EXPECT_TRUE(str_eq(rv));

    auto str_ne = CSVReader::col("mainroad").cmp_ne(std::string("no"));
    EXPECT_TRUE(str_ne(rv));
}

TEST(RowViewTest, EmptyRowView) {
    constexpr CSVReader::RowView empty;
    EXPECT_EQ(empty.size(), 0);

    auto result = empty.get<int>(0);
    EXPECT_FALSE(result.has_value());

    const auto headers = empty.get_headers_ptr();
    EXPECT_EQ(headers, nullptr);
}

TEST(RowViewTest, RowViewWithoutHeaders) {
    CSVReader::CSVParser<','> parser(dataFile("housing.csv"));
    auto raw = parser.read_row();
    ASSERT_TRUE(raw.has_value());

    CSVReader::CSVRow& r = *raw;

    CSVReader::RowView rv(r.raw_fields(), nullptr);

    auto price = rv.get<int>(0);
    ASSERT_TRUE(price.has_value());
    EXPECT_EQ(*price, 13300000);

    auto result = rv.get_by_name<int>("price");
    EXPECT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), "No headers available for name lookup");

    auto idx = rv.index_of_name("price");
    EXPECT_FALSE(idx.has_value());
}

TEST(RowViewTest, InvalidTypeParsing) {
    CSVReader::CSVParser<','> parser(dataFile("housing.csv"));
    auto raw = parser.read_row();
    ASSERT_TRUE(raw.has_value());

    CSVReader::CSVRow& r = *raw;
    CSVReader::RowView rv(r.raw_fields(), &parser.headers());

    auto result = rv.get<int>(12);
    EXPECT_FALSE(result.has_value());
    EXPECT_FALSE(result.error().empty());

    auto result2 = rv.get_by_name<int>("mainroad");
    EXPECT_FALSE(result2.has_value());
}

TEST(RowViewTest, ComplexPredicateCombinations) {
    CSVReader::CSVParser<','> parser(dataFile("housing.csv"));
    auto raw = parser.read_row();
    ASSERT_TRUE(raw.has_value());

    CSVReader::CSVRow& r = *raw;
    CSVReader::RowView rv(r.raw_fields(), &parser.headers());

    auto p1 = CSVReader::col("price").cmp_gt(10000000);
    auto p2 = CSVReader::col("bedrooms").cmp_eq(4);
    auto p3 = CSVReader::col("area").cmp_ge(7000);

    auto complex1 = (p1 && p2) || !p3;
    EXPECT_TRUE(complex1(rv));

    auto complex2 = (p1 || p2) && p3;
    EXPECT_TRUE(complex2(rv));

    auto complex3 = !(p1 && p2);
    EXPECT_FALSE(complex3(rv));

    auto complex4 = !p1 || !p2;
    EXPECT_FALSE(complex4(rv));
}

TEST(RowViewTest, GetHeadersPointer) {
    CSVReader::CSVParser<','> parser(dataFile("housing.csv"));
    auto raw = parser.read_row();
    ASSERT_TRUE(raw.has_value());

    CSVReader::CSVRow& r = *raw;
    CSVReader::RowView rv(r.raw_fields(), &parser.headers());

    auto headers = rv.get_headers_ptr();
    ASSERT_NE(headers, nullptr);
    EXPECT_EQ(headers->size(), 13);
    EXPECT_EQ((*headers)[0], "price");
    EXPECT_EQ((*headers)[12], "furnishingstatus");

    CSVReader::RowView rv_no_headers(r.raw_fields(), nullptr);
    auto no_headers = rv_no_headers.get_headers_ptr();
    EXPECT_EQ(no_headers, nullptr);
}

TEST(RowViewTest, MultipleRowsWithPredicates) {
    CSVReader::CSVParser<','> parser(dataFile("housing.csv"));

    auto pred_expensive = CSVReader::col("price").cmp_gt(10000000);
    auto pred_large = CSVReader::col("area").cmp_gt(8000);

    int expensive_count = 0;
    int large_count = 0;
    int both_count = 0;

    while (auto row_opt = parser.read_row()) {
        CSVReader::CSVRow& r = *row_opt;
        CSVReader::RowView rv(r.raw_fields(), &parser.headers());

        if (pred_expensive(rv)) expensive_count++;
        if (pred_large(rv)) large_count++;
        if ((pred_expensive && pred_large)(rv)) both_count++;
    }

    EXPECT_GT(expensive_count, 0);
    EXPECT_GT(large_count, 0);
    EXPECT_GT(both_count, 0);
    EXPECT_LE(both_count, expensive_count);
    EXPECT_LE(both_count, large_count);
}

TEST(RowViewTest, StringComparisons) {
    CSVReader::CSVParser<','> parser(dataFile("housing.csv"));
    auto raw = parser.read_row();
    ASSERT_TRUE(raw.has_value());

    CSVReader::CSVRow& r = *raw;
    CSVReader::RowView rv(r.raw_fields(), &parser.headers());

    auto eq =
        CSVReader::col("furnishingstatus").cmp_eq(std::string("furnished"));
    EXPECT_TRUE(eq(rv));

    auto ne =
        CSVReader::col("furnishingstatus").cmp_ne(std::string("unfurnished"));
    EXPECT_TRUE(ne(rv));

    auto mainroad_yes = CSVReader::col("mainroad").cmp_eq(std::string("yes"));
    EXPECT_TRUE(mainroad_yes(rv));
}

TEST(RowViewTest, ChainedLogicalOperations) {
    CSVReader::CSVParser<','> parser(dataFile("housing.csv"));
    auto raw = parser.read_row();
    ASSERT_TRUE(raw.has_value());

    CSVReader::CSVRow& r = *raw;
    CSVReader::RowView rv(r.raw_fields(), &parser.headers());

    auto all_and = CSVReader::col("price").cmp_gt(10000000) &&
                   CSVReader::col("bedrooms").cmp_ge(3) &&
                   CSVReader::col("area").cmp_gt(5000) &&
                   CSVReader::col("mainroad").cmp_eq(std::string("yes"));
    EXPECT_TRUE(all_and(rv));

    auto all_or = CSVReader::col("price").cmp_lt(1000000) ||
                  CSVReader::col("bedrooms").cmp_eq(10) ||
                  CSVReader::col("area").cmp_eq(7420);
    EXPECT_TRUE(all_or(rv));
}

TEST(RowViewTest, CompileTimeNameLookupAllTypes) {
    CSVReader::CSVParser<','> parser(dataFile("housing.csv"));
    auto raw = parser.read_row();
    ASSERT_TRUE(raw.has_value());

    CSVReader::CSVRow& r = *raw;
    CSVReader::RowView rv(r.raw_fields(), &parser.headers());

    auto price = rv.get_by_name_ct<int, CSVReader::fixed_string<5>("price")>();
    ASSERT_TRUE(price.has_value());
    EXPECT_EQ(*price, 13300000);

    auto area_d =
        rv.get_by_name_ct<double, CSVReader::fixed_string<4>("area")>();
    ASSERT_TRUE(area_d.has_value());
    EXPECT_DOUBLE_EQ(*area_d, 7420.0);

    auto furnish =
        rv.get_by_name_ct<std::string,
                          CSVReader::fixed_string<16>("furnishingstatus")>();
    ASSERT_TRUE(furnish.has_value());
    EXPECT_EQ(*furnish, "furnished");
}

TEST(RowViewTest, ErrorMessageValidation) {
    CSVReader::CSVParser<','> parser(dataFile("housing.csv"));
    auto raw = parser.read_row();
    ASSERT_TRUE(raw.has_value());

    CSVReader::CSVRow& r = *raw;
    CSVReader::RowView rv(r.raw_fields(), &parser.headers());

    auto oob = rv.get<int>(999);
    EXPECT_FALSE(oob.has_value());
    EXPECT_NE(oob.error().find("out of range"), std::string::npos);

    auto not_found = rv.get_by_name<int>("nonexistent_column");
    EXPECT_FALSE(not_found.has_value());
    EXPECT_NE(not_found.error().find("not found"), std::string::npos);

    CSVReader::RowView rv_no_headers(r.raw_fields(), nullptr);
    auto no_headers = rv_no_headers.get_by_name<int>("price");
    EXPECT_FALSE(no_headers.has_value());
    EXPECT_NE(no_headers.error().find("No headers"), std::string::npos);
}

using CSVReader::col;
using CSVReader::col_ct;
using CSVReader::col_idx;
using CSVReader::CSVRow;
using CSVReader::RowPredicate;
using CSVReader::RowView;
using Strings = std::vector<std::string>;

static CSVRow make_row(Strings fields) { return CSVRow(std::move(fields)); }

static RowView view_of(const CSVRow& row, const Strings* headers = nullptr) {
    return RowView(std::span<const std::string_view>(row.raw_fields().data(),
                                                     row.raw_fields().size()),
                   headers);
}

TEST(CSVRowCopyTest, CopySurvivesOriginal) {
    std::optional<CSVRow> original = make_row({"hello", "world"});
    const CSVRow copy = *original;
    original.reset();
    EXPECT_EQ(copy[0], "hello");
    EXPECT_EQ(copy[1], "world");
}

TEST(CSVRowCopyTest, CopyViewsPointIntoOwnStorage) {
    const CSVRow a = make_row({"x"});
    const CSVRow b = a;
    EXPECT_NE(a[0].data(), b[0].data());
}

TEST(CSVRowCopyTest, CopyAssignmentSurvivesOriginal) {
    CSVRow target = make_row({"old", "values", "here"});
    {
        const CSVRow source = make_row({"new"});
        target = source;
    }
    ASSERT_EQ(target.size(), 1u);
    EXPECT_EQ(target[0], "new");
}

TEST(CSVRowCopyTest, SelfAssignment) {
    CSVRow r = make_row({"a", "b"});
    const CSVRow& alias = r;
    r = alias;
    EXPECT_EQ(r[0], "a");
    EXPECT_EQ(r[1], "b");
}

TEST(CSVRowCopyTest, MoveKeepsShortStringViewsValid) {
    CSVRow a = make_row({"s", "short", std::string(100, 'L')});
    const CSVRow b = std::move(a);
    EXPECT_EQ(b[0], "s");
    EXPECT_EQ(b[1], "short");
    EXPECT_EQ(b[2], std::string(100, 'L'));
}

TEST(CSVRowCopyTest, MoveAssignment) {
    CSVRow target = make_row({"old"});
    target = make_row({"a", "bb"});
    ASSERT_EQ(target.size(), 2u);
    EXPECT_EQ(target[1], "bb");
}

TEST(CSVRowCopyTest, CopiesInsideVectorSurviveReallocation) {
    std::vector<CSVRow> rows;
    for (int i = 0; i < 100; ++i) rows.push_back(make_row({std::to_string(i)}));
    const auto copy = rows;
    rows.clear();
    EXPECT_EQ(copy[0][0], "0");
    EXPECT_EQ(copy[99][0], "99");
}

TEST(CSVRowCopyTest, IsNothrowMovable) {
    static_assert(std::is_nothrow_move_constructible_v<CSVRow>);
    static_assert(std::is_nothrow_move_assignable_v<CSVRow>);
}

TEST(CSVRowCopyTest, CopyOfEmptyRow) {
    const CSVRow a;
    const CSVRow b = a;
    EXPECT_EQ(b.size(), 0u);
}

TEST(CSVRowAccessTest, OutOfRangeThrows) {
    const CSVRow r = make_row({"a"});
    EXPECT_THROW((void)r[1], std::out_of_range);
    EXPECT_THROW((void)CSVRow{}[0], std::out_of_range);
}

TEST(CSVRowAccessTest, AsOutOfRangeIsError) {
    const CSVRow r = make_row({"1"});
    EXPECT_FALSE(r.as<int>(1).has_value());
    EXPECT_EQ(r.as<int>(0), 1);
}

TEST(CSVRowAccessTest, AsIsStrict) {
    const CSVRow r = make_row({"88.0", "12abc", ""});
    EXPECT_FALSE(r.as<int>(0).has_value());
    EXPECT_FALSE(r.as<int>(1).has_value());
    EXPECT_FALSE(r.as<int>(2).has_value());
    EXPECT_EQ(r.as<double>(0), 88.0);
}

TEST(RowViewShortRowTest, NameLookupPastRowEndIsError) {
    const Strings headers{"a", "b", "c"};
    const CSVRow r = make_row({"1", "2"});
    const auto rv = view_of(r, &headers);
    const auto v = rv.get_by_name<int>("c");
    ASSERT_FALSE(v.has_value());
    EXPECT_NE(v.error().find("missing"), std::string::npos);
    EXPECT_EQ(rv.get_by_name<int>("b"), 2);
}

TEST(RowViewShortRowTest, CompileTimeNameLookupPastRowEndIsError) {
    const Strings headers{"a", "b", "c"};
    const CSVRow r = make_row({"1"});
    const auto rv = view_of(r, &headers);
    EXPECT_FALSE((rv.get_by_name_ct<int, "c">().has_value()));
    EXPECT_EQ((rv.get_by_name_ct<int, "a">()), 1);
}

TEST(RowViewShortRowTest, PredicateOnMissingFieldIsFalse) {
    const Strings headers{"a", "b", "c"};
    const CSVRow r = make_row({"1"});
    const auto rv = view_of(r, &headers);
    EXPECT_FALSE(col("c").cmp_eq(1)(rv));
    EXPECT_FALSE(col_ct<"c">().cmp_eq(1)(rv));
    EXPECT_FALSE(col_idx(5).cmp_eq(1)(rv));
}

TEST(RowViewShortRowTest, EmptyRowWithHeaders) {
    const Strings headers{"a"};
    const CSVRow r;
    const auto rv = view_of(r, &headers);
    EXPECT_FALSE(rv.get_by_name<int>("a").has_value());
    EXPECT_FALSE(rv.get<int>(0).has_value());
}

TEST(RowViewLongRowTest, FieldsBeyondHeadersReachableByIndex) {
    const Strings headers{"a"};
    const CSVRow r = make_row({"1", "2", "3"});
    const auto rv = view_of(r, &headers);
    EXPECT_EQ(rv.get<int>(2), 3);
    EXPECT_EQ(rv.size(), 3u);
}

TEST(RowViewHeaderTest, DuplicateHeaderNamesUseFirst) {
    const Strings headers{"x", "y", "x"};
    const CSVRow r = make_row({"1", "2", "3"});
    const auto rv = view_of(r, &headers);
    EXPECT_EQ(rv.index_of_name("x"), std::optional<std::size_t>{0});
    EXPECT_EQ(rv.get_by_name<int>("x"), 1);
}

TEST(RowViewHeaderTest, LookupIsCaseSensitive) {
    const Strings headers{"Price"};
    const CSVRow r = make_row({"5"});
    const auto rv = view_of(r, &headers);
    EXPECT_FALSE(rv.get_by_name<int>("price").has_value());
    EXPECT_EQ(rv.get_by_name<int>("Price"), 5);
}

TEST(RowViewHeaderTest, LookupDoesNotTrim) {
    const Strings headers{" a "};
    const CSVRow r = make_row({"5"});
    const auto rv = view_of(r, &headers);
    EXPECT_FALSE(rv.index_of_name("a").has_value());
    EXPECT_EQ(rv.index_of_name(" a "), std::optional<std::size_t>{0});
}

TEST(RowViewHeaderTest, EmptyHeaderName) {
    const Strings headers{"", "b"};
    const CSVRow r = make_row({"7", "8"});
    const auto rv = view_of(r, &headers);
    EXPECT_EQ(rv.get_by_name<int>(""), 7);
}

TEST(RowViewHeaderTest, NoHeadersMeansNoNameLookup) {
    const CSVRow r = make_row({"1"});
    const auto rv = view_of(r);
    EXPECT_FALSE(rv.get_by_name<int>("a").has_value());
    EXPECT_FALSE((rv.get_by_name_ct<int, "a">().has_value()));
    EXPECT_FALSE(rv.index_of_name("a").has_value());
    EXPECT_FALSE(col("a").cmp_eq(1)(rv));
    EXPECT_TRUE(col_idx(0).cmp_eq(1)(rv));
}

TEST(RowViewDefaultTest, DefaultConstructed) {
    const RowView rv;
    EXPECT_EQ(rv.size(), 0u);
    EXPECT_EQ(rv.get_headers_ptr(), nullptr);
    EXPECT_FALSE(rv.get<int>(0).has_value());
    EXPECT_FALSE((rv.get<0, int>().has_value()));
    EXPECT_FALSE(rv.try_get<int>(0).has_value());
}

TEST(RowViewParseTest, StrictNumericParsing) {
    const CSVRow r = make_row({"88.0", " 5", "7"});
    const auto rv = view_of(r);
    EXPECT_FALSE(rv.get<int>(0).has_value());
    EXPECT_FALSE(rv.get<int>(1).has_value());
    EXPECT_EQ(rv.try_get<int>(2), std::optional{7});
    EXPECT_FALSE(rv.try_get<int>(0).has_value());
}

TEST(RowViewParseTest, EmptyFieldAsStringIsEmpty) {
    const CSVRow r = make_row({""});
    const auto rv = view_of(r);
    EXPECT_EQ(rv.get<std::string>(0), "");
    EXPECT_FALSE(rv.get<int>(0).has_value());
}

TEST(RowViewParseTest, CompileTimeIndexOutOfRange) {
    const CSVRow r = make_row({"1"});
    const auto rv = view_of(r);
    const auto v = rv.get<3, int>();
    ASSERT_FALSE(v.has_value());
    EXPECT_NE(v.error().find("out of range"), std::string::npos);
}

TEST(PredicateTest, UnparseableFieldComparesFalse) {
    const Strings headers{"n"};
    const CSVRow r = make_row({"abc"});
    const auto rv = view_of(r, &headers);
    EXPECT_FALSE(col("n").cmp_eq(1)(rv));
    EXPECT_FALSE(col("n").cmp_ne(1)(rv));
    EXPECT_FALSE(col("n").cmp_lt(1)(rv));
    EXPECT_FALSE(col("n").cmp_ge(1)(rv));
}

TEST(PredicateTest, NegationOfUnparseableIsTrue) {
    const Strings headers{"n"};
    const CSVRow r = make_row({""});
    const auto rv = view_of(r, &headers);
    EXPECT_TRUE((!col("n").cmp_eq(1))(rv));
}

TEST(PredicateTest, StringComparisonsAreExact) {
    const Strings headers{"name"};
    const CSVRow r = make_row({"Alice "});
    const auto rv = view_of(r, &headers);
    EXPECT_FALSE(col("name").cmp_eq(std::string("Alice"))(rv));
    EXPECT_TRUE(col("name").cmp_eq(std::string("Alice "))(rv));
}

TEST(PredicateTest, BoundaryComparisons) {
    const Strings headers{"n"};
    const CSVRow r = make_row({"5"});
    const auto rv = view_of(r, &headers);
    EXPECT_TRUE(col("n").cmp_le(5)(rv));
    EXPECT_TRUE(col("n").cmp_ge(5)(rv));
    EXPECT_FALSE(col("n").cmp_lt(5)(rv));
    EXPECT_FALSE(col("n").cmp_gt(5)(rv));
}

TEST(PredicateTest, DoubleColumnComparedAsDouble) {
    const Strings headers{"x"};
    const CSVRow r = make_row({"2.5"});
    const auto rv = view_of(r, &headers);
    EXPECT_TRUE(col("x").cmp_gt(2.0)(rv));
    EXPECT_FALSE(col("x").cmp_gt(2)(rv));
}

TEST(PredicateTest, ReusableAcrossRowsAndCopies) {
    const Strings headers{"n"};
    const RowPredicate p = col("n").cmp_gt(10);
    const RowPredicate copy = p;
    const CSVRow big = make_row({"20"});
    const CSVRow small = make_row({"3"});
    EXPECT_TRUE(p(view_of(big, &headers)));
    EXPECT_FALSE(p(view_of(small, &headers)));
    EXPECT_TRUE(copy(view_of(big, &headers)));
}

TEST(PredicateTest, SelectorOutlivesTemporaryName) {
    RowPredicate p;
    {
        std::string name = "n";
        p = col(name).cmp_eq(1);
        name = "changed";
    }
    const Strings headers{"n"};
    const CSVRow r = make_row({"1"});
    EXPECT_TRUE(p(view_of(r, &headers)));
}

TEST(PredicateTest, CombinatorsShortCircuit) {
    const Strings headers{"n"};
    const CSVRow r = make_row({"1"});
    const auto rv = view_of(r, &headers);
    int calls = 0;
    const RowPredicate counting = [&calls](const RowView&) {
        ++calls;
        return true;
    };
    EXPECT_FALSE((col("n").cmp_eq(2) && counting)(rv));
    EXPECT_EQ(calls, 0);
    EXPECT_TRUE((col("n").cmp_eq(1) || counting)(rv));
    EXPECT_EQ(calls, 0);
}

TEST(PredicateTest, DoubleNegation) {
    const Strings headers{"n"};
    const CSVRow r = make_row({"1"});
    const auto rv = view_of(r, &headers);
    const RowPredicate p = col("n").cmp_eq(1);
    EXPECT_EQ((!!p)(rv), p(rv));
}

TEST(PredicateTest, DeeplyNestedCombination) {
    const Strings headers{"n"};
    const CSVRow r = make_row({"7"});
    const auto rv = view_of(r, &headers);
    RowPredicate p = col("n").cmp_eq(0);
    for (int i = 1; i < 200; ++i) p = std::move(p) || col("n").cmp_eq(i);
    EXPECT_TRUE(p(rv));
}

TEST(FixedStringTest, StringLiteralTemplateArguments) {
    const Strings headers{"price", "area"};
    const CSVRow r = make_row({"100", "2.5"});
    const auto rv = view_of(r, &headers);
    EXPECT_EQ((rv.get_by_name_ct<int, "price">()), 100);
    EXPECT_EQ((rv.get_by_name_ct<double, "area">()), 2.5);
    EXPECT_TRUE(col_ct<"price">().cmp_eq(100)(rv));
}

TEST(FixedStringTest, ExplicitSizeStillWorks) {
    const Strings headers{"price"};
    const CSVRow r = make_row({"100"});
    const auto rv = view_of(r, &headers);
    EXPECT_EQ((rv.get_by_name_ct<int, CSVReader::fixed_string<5>("price")>()),
              100);
}

TEST(FixedStringTest, DeducesLengthWithoutTerminator) {
    constexpr CSVReader::fixed_string s("abc");
    static_assert(
        std::is_same_v<decltype(s), const CSVReader::fixed_string<3>>);
    static_assert(static_cast<std::string_view>(s) == "abc");
}

TEST(RowViewRawTest, InRange) {
    const CSVRow r = make_row({"a", "b"});
    const auto rv = view_of(r);
    EXPECT_EQ(rv.raw(0), "a");
    EXPECT_EQ(rv.raw(1), "b");
}

#ifndef NDEBUG
TEST(RowViewRawDeathTest, OutOfRangeAssertsInDebugBuilds) {
    const CSVRow r = make_row({"a"});
    const auto rv = view_of(r);
    EXPECT_DEATH((void)rv.raw(1), "out of range");
    EXPECT_DEATH((void)RowView{}.raw(0), "out of range");
}
#endif

TEST(RowPredicateTest, ComparisonsAreStructured) {
    EXPECT_TRUE(col("a").cmp_eq(1).is_structured());
    EXPECT_TRUE(col_idx(0).cmp_lt(2.5).is_structured());
    EXPECT_TRUE(col_ct<"a">().cmp_ne(std::string("x")).is_structured());
    EXPECT_TRUE(
        ((col("a").cmp_eq(1) && !col("b").cmp_gt(2)) || col("c").cmp_le(3))
            .is_structured());
}

TEST(RowPredicateTest, CallablesAreNotStructured) {
    const RowPredicate lambda = [](const RowView&) { return true; };
    EXPECT_FALSE(lambda.is_structured());
    EXPECT_FALSE((col("a").cmp_eq(1) && lambda).is_structured());
    EXPECT_FALSE((!lambda).is_structured());
}

TEST(RowPredicateTest, EmptyPredicate) {
    const RowPredicate empty;
    EXPECT_FALSE(static_cast<bool>(empty));
    EXPECT_FALSE(empty.is_structured());
    EXPECT_THROW((void)empty(RowView{}), std::bad_function_call);
    EXPECT_THROW((void)(col("a").cmp_eq(1) || empty)(RowView{}),
                 std::bad_function_call);
    EXPECT_FALSE((col("a").cmp_eq(1) && empty).is_structured());
}

TEST(RowPredicateTest, NonEmptyConvertsToTrue) {
    EXPECT_TRUE(static_cast<bool>(col("a").cmp_eq(1)));
    const RowPredicate lambda = [](const RowView&) { return false; };
    EXPECT_TRUE(static_cast<bool>(lambda));
}

TEST(RowPredicateTest, UsableAsStdFunction) {
    const Strings headers{"n"};
    const CSVRow r = make_row({"5"});
    const std::function<bool(const RowView&)> fn = col("n").cmp_eq(5);
    EXPECT_TRUE(fn(view_of(r, &headers)));
}

TEST(RowPredicateTest, AcceptsCallablesReturningConvertibleToBool) {
    const RowPredicate p = [](const RowView& rv) { return rv.size(); };
    const CSVRow r = make_row({"a"});
    EXPECT_TRUE(p(view_of(r)));
    EXPECT_FALSE(p(RowView{}));
}

TEST(RowPredicateTest, CopiesShareTheSameCondition) {
    const Strings headers{"n"};
    const CSVRow r = make_row({"7"});
    const RowPredicate a = col("n").cmp_gt(5);
    RowPredicate b;
    b = a;
    EXPECT_EQ(a(view_of(r, &headers)), b(view_of(r, &headers)));
    EXPECT_TRUE(b.is_structured());
}

TEST(ColumnSelectorTest, ResolvesAgainstNameLists) {
    const Strings names{"a", "b", "a"};
    EXPECT_EQ(col("a").resolve_index(std::span<const std::string>(names)),
              std::optional<std::size_t>{0});
    EXPECT_EQ(col("b").resolve_index(std::span<const std::string>(names)),
              std::optional<std::size_t>{1});
    EXPECT_FALSE(col("z").resolve_index(std::span<const std::string>(names)));
    EXPECT_EQ(col_idx(2).resolve_index(std::span<const std::string>(names)),
              std::optional<std::size_t>{2});
    EXPECT_FALSE(col_idx(3).resolve_index(std::span<const std::string>(names)));
}
