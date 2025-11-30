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
