#include <gtest/gtest.h>

#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "csvreader/parser.hpp"
#include "csvreader/row.hpp"

static std::string dataFile(const std::string_view f) {
    return std::string(TEST_DATA_DIR) + "/" + f.data();
}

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