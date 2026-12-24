#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <format>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "ReferenceRead.hpp"
#include "TestHelpers.hpp"
#include "csvreader/csvreader.hpp"

using CSVReader::AnyColumn;
using CSVReader::col;
using CSVReader::col_ct;
using CSVReader::Column;
using CSVReader::CSVParser;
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
using OptB = std::optional<bool>;
using OptS = std::optional<std::string>;
using Names = std::vector<std::string>;
using Shape = std::pair<std::size_t, std::size_t>;

static ::testing::AssertionResult frames_equal(const DataFrame& expected,
                                               const DataFrame& actual) {
    if (expected.columns() != actual.columns())
        return ::testing::AssertionFailure() << "column names differ";
    if (expected.num_rows() != actual.num_rows())
        return ::testing::AssertionFailure()
               << "rows: expected " << expected.num_rows() << ", got "
               << actual.num_rows();
    for (const auto& name : expected.columns()) {
        const auto* e = expected.column(name);
        const auto* a = actual.column(name);
        if (CSVReader::dtype_of(*e) != CSVReader::dtype_of(*a))
            return ::testing::AssertionFailure()
                   << "column '" << name << "': dtype expected "
                   << static_cast<int>(CSVReader::dtype_of(*e)) << ", got "
                   << static_cast<int>(CSVReader::dtype_of(*a));
        std::optional<std::string> problem;
        std::visit(
            [&]<typename T>(const Column<T>& ec) {
                const auto& ac = std::get<Column<T>>(*a);
                if (ec.null_count() != ac.null_count())
                    problem =
                        std::format("column '{}': null_count {} vs {}", name,
                                    ec.null_count(), ac.null_count());
                for (std::size_t r = 0; !problem && r < ec.size(); ++r)
                    if (ec[r] != ac[r])
                        problem =
                            std::format("column '{}': row {} differs", name, r);
            },
            *e);
        if (problem) return ::testing::AssertionFailure() << *problem;
    }
    return ::testing::AssertionSuccess();
}

static DataFrame must_read(const std::string& path,
                           const ReadOptions& opt = {}) {
    auto df = CSVReader::read(path, opt);
    EXPECT_TRUE(df.has_value()) << (df ? "" : df.error().message);
    return df ? std::move(*df) : DataFrame{};
}

static DataFrame must_read_text(const std::string_view text,
                                const ReadOptions& opt = {}) {
    const TempCsv f(text);
    return must_read(f.path(), opt);
}

static std::string quote(const std::string_view s) {
    std::string out = "\"";
    for (const char c : s) {
        if (c == '"') out += '"';
        out += c;
    }
    return out + "\"";
}

TEST(HousingEndToEndTest, ShapeAndTypes) {
    const auto df = must_read(dataFile("housing.csv"));
    EXPECT_EQ(df.shape(), (Shape{545, 13}));
    EXPECT_EQ(
        df.columns(),
        (Names{"price", "area", "bedrooms", "bathrooms", "stories", "mainroad",
               "guestroom", "basement", "hotwaterheating", "airconditioning",
               "parking", "prefarea", "furnishingstatus"}));
    for (const auto& name : df.columns()) {
        EXPECT_EQ(std::visit([](const auto& c) { return c.null_count(); },
                             *df.column(name)),
                  0u)
            << name;
    }
}

TEST(HousingEndToEndTest, PriceStatsMatchReference) {
    const auto df = must_read(dataFile("housing.csv"));
    const auto& price = column_of<std::int64_t>(df, "price");
    EXPECT_EQ(price.sum(), 2'597'867'440);
    EXPECT_DOUBLE_EQ(*price.mean(), 4766729.247706422);
    EXPECT_EQ(price.min(), OptI{1'750'000});
    EXPECT_EQ(price.max(), OptI{13'300'000});
    EXPECT_EQ(CSVReader::stats::median(price), OptD{4'340'000.0});
    EXPECT_NEAR(*price.std(), 1870439.6156573922, 1e-6);
    EXPECT_NEAR(*CSVReader::stats::variance(price), 3498544355820.5728, 1.0);
}

TEST(HousingEndToEndTest, AreaStatsMatchReference) {
    const auto df = must_read(dataFile("housing.csv"));
    const auto& area = column_of<std::int64_t>(df, "area");
    EXPECT_EQ(area.sum(), 2'807'045);
    EXPECT_DOUBLE_EQ(*area.mean(), 5150.54128440367);
    EXPECT_EQ(area.min(), OptI{1650});
    EXPECT_EQ(area.max(), OptI{16200});
    EXPECT_EQ(CSVReader::stats::median(area), OptD{4600.0});
    EXPECT_NEAR(*area.std(), 2170.141022508803, 1e-9);
}

TEST(HousingEndToEndTest, SmallIntColumnsMatchReference) {
    const auto df = must_read(dataFile("housing.csv"));
    const auto& bedrooms = column_of<std::int64_t>(df, "bedrooms");
    EXPECT_EQ(bedrooms.sum(), 1616);
    EXPECT_NEAR(*bedrooms.std(), 0.7380638605685743, 1e-12);
    const auto& parking = column_of<std::int64_t>(df, "parking");
    EXPECT_EQ(parking.sum(), 378);
    EXPECT_EQ(CSVReader::stats::median(parking), OptD{0.0});
    EXPECT_NEAR(*parking.std(), 0.8615857504605413, 1e-12);
}

TEST(HousingEndToEndTest, ValueCountsAndUnique) {
    const auto df = must_read(dataFile("housing.csv"));
    const auto& furnishing = column_of<std::string>(df, "furnishingstatus");
    const std::vector<std::pair<std::string, std::size_t>> expected{
        {"semi-furnished", 227}, {"unfurnished", 178}, {"furnished", 140}};
    EXPECT_EQ(furnishing.value_counts(), expected);
    EXPECT_EQ(furnishing.unique(),
              (Names{"furnished", "semi-furnished", "unfurnished"}));

    const auto& bedrooms = column_of<std::int64_t>(df, "bedrooms");
    const std::vector<std::pair<std::int64_t, std::size_t>> bed_counts{
        {3, 300}, {2, 136}, {4, 95}, {5, 10}, {6, 2}, {1, 2}};
    EXPECT_EQ(bedrooms.value_counts(), bed_counts);
    EXPECT_EQ(bedrooms.unique(), (std::vector<std::int64_t>{4, 3, 5, 2, 6, 1}));
}

TEST(HousingEndToEndTest, FiltersMatchReference) {
    const auto df = must_read(dataFile("housing.csv"));
    EXPECT_EQ(df.filter(col("bedrooms").cmp_ge(4) &&
                        col("airconditioning").cmp_eq("yes"s))
                  .num_rows(),
              43u);
    EXPECT_EQ(df.filter(col("price").cmp_gt(5'000'000) ||
                        col_ct<"prefarea">().cmp_eq("yes"s))
                  .num_rows(),
              238u);
    EXPECT_EQ(df.filter(!col("mainroad").cmp_eq("yes"s)).num_rows(), 77u);
}

TEST(HousingEndToEndTest, FilterThenStats) {
    const auto df = must_read(dataFile("housing.csv"));
    const auto furnished =
        df.filter(col("furnishingstatus").cmp_eq("furnished"s));
    EXPECT_EQ(furnished.num_rows(), 140u);
    EXPECT_DOUBLE_EQ(*column_of<std::int64_t>(furnished, "price").mean(),
                     5495696.0);
    EXPECT_EQ(column_of<std::int64_t>(furnished, "area").max(), OptI{13200});
    EXPECT_EQ(column_of<std::string>(furnished, "furnishingstatus").unique(),
              (Names{"furnished"}));
}

TEST(HousingEndToEndTest, HeadTailSelect) {
    const auto df = must_read(dataFile("housing.csv"));
    const auto last = df.tail(1);
    EXPECT_EQ((column_of<std::int64_t>(last, "price"))[0], OptI{1'750'000});
    EXPECT_EQ((column_of<std::string>(last, "furnishingstatus"))[0],
              OptS{"unfurnished"});

    const auto picked = df.head(101).tail(1).select({"price", "prefarea"});
    ASSERT_TRUE(picked.has_value());
    EXPECT_EQ(picked->shape(), (Shape{1, 2}));
    EXPECT_EQ((column_of<std::int64_t>(*picked, "price"))[0], OptI{6'230'000});
    EXPECT_EQ((column_of<std::string>(*picked, "prefarea"))[0], OptS{"yes"});
}

TEST(HousingEndToEndTest, AgreesWithRawParser) {
    const auto df = must_read(dataFile("housing.csv"));
    CSVParser<','> parser(dataFile("housing.csv"));
    std::size_t r = 0;
    while (const auto row = parser.read_row()) {
        ASSERT_LT(r, df.num_rows());
        for (std::size_t c = 0; c < row->size(); ++c) {
            const auto& name = df.columns()[c];
            const std::string raw((*row)[c]);
            std::visit(
                [&]<typename T>(const Column<T>& column) {
                    if constexpr (std::same_as<T, std::int64_t>) {
                        EXPECT_EQ(std::to_string(*column[r]), raw)
                            << name << " row " << r;
                    } else if constexpr (std::same_as<T, std::string>) {
                        EXPECT_EQ(*column[r], raw) << name << " row " << r;
                    } else {
                        ADD_FAILURE() << "unexpected type for " << name;
                    }
                },
                *df.column(name));
        }
        ++r;
    }
    EXPECT_EQ(r, df.num_rows());
}

TEST(HousingEndToEndTest, ReformattedCopyReadsTheSame) {
    const auto original = must_read(dataFile("housing.csv"));
    CSVParser<','> parser(dataFile("housing.csv"));
    std::string text = "\xEF\xBB\xBF";
    const auto write_row = [&text](const std::vector<std::string>& fields) {
        for (std::size_t i = 0; i < fields.size(); ++i) {
            if (i) text += ';';
            text += i % 2 ? quote(fields[i]) : fields[i];
        }
        text += "\r\n";
    };
    write_row(parser.headers());
    while (const auto row = parser.read_row())
        write_row({row->raw_fields().begin(), row->raw_fields().end()});
    ReadOptions opt;
    opt.delimiter = ';';
    EXPECT_TRUE(frames_equal(original, must_read_text(text, opt)));
}

TEST(WorkflowEndToEndTest, MessyEmployeeFile) {
    const std::string text =
        "\xEF\xBB\xBF"
        "id,name,dept,salary,remote,start_year,notes\r\n"
        "1,\"Smith, Anna\",Eng,120000.50,true,2019,\"Leads \"\"Core\"\" "
        "team\"\r\n"
        "2,Bob,Eng,95000,false,2021,\r\n"
        "3,\"Chloé Dubois\",Sales,NA,TRUE,2018,\"Multi\r\nline note\"\r\n"
        "\r\n"
        "4,Dan,Sales,70000.25,null,N/A,plain\r\n"
        "5,\"Eve\",Ops,88000,False,2020,\"Has, comma\"\r\n"
        "6,Frank,,,,,\r\n";
    const auto df = must_read_text(text);

    EXPECT_EQ(df.shape(), (Shape{6, 7}));
    EXPECT_EQ(
        df.dtypes(),
        (std::vector{DType::Int64, DType::String, DType::String, DType::Double,
                     DType::Bool, DType::Int64, DType::String}));

    const auto& name = column_of<std::string>(df, "name");
    EXPECT_EQ(name[0], OptS{"Smith, Anna"});
    EXPECT_EQ(name[2], OptS{"Chlo\xC3\xA9 Dubois"});

    const auto& notes = column_of<std::string>(df, "notes");
    EXPECT_EQ(notes[0], OptS{"Leads \"Core\" team"});
    EXPECT_EQ(notes[2], OptS{"Multi\r\nline note"});
    EXPECT_EQ(notes.null_count(), 2u);

    const auto& salary = column_of<double>(df, "salary");
    EXPECT_EQ(salary.null_count(), 2u);
    EXPECT_DOUBLE_EQ(salary.sum(), 120000.50 + 95000 + 70000.25 + 88000);
    EXPECT_EQ(salary.max(), OptD{120000.50});

    const auto& remote = column_of<bool>(df, "remote");
    EXPECT_EQ(remote[2], OptB{true});
    EXPECT_EQ(remote[4], OptB{false});
    EXPECT_EQ(remote.null_count(), 2u);

    EXPECT_EQ(column_of<std::int64_t>(df, "start_year").null_count(), 2u);
    EXPECT_EQ(column_of<std::string>(df, "dept").value_counts().front(),
              (std::pair<std::string, std::size_t>{"Eng", 2}));

    const auto eng =
        df.filter(col("dept").cmp_eq("Eng"s) && col("salary").cmp_gt(100000.0));
    ASSERT_EQ(eng.num_rows(), 1u);
    EXPECT_EQ((column_of<std::int64_t>(eng, "id"))[0], OptI{1});

    const auto summary =
        df.filter(col("remote").cmp_eq("true"s)).select({"name", "salary"});
    ASSERT_TRUE(summary.has_value());
    EXPECT_EQ(summary->shape(), (Shape{2, 2}));
    EXPECT_TRUE(column_of<double>(*summary, "salary").is_null(1));
}

TEST(WorkflowEndToEndTest, OverridesAndCustomNulls) {
    const std::string text =
        "code|qty|price|flag\n"
        "007|5|1.5|yes\n"
        "010|-|2|no\n"
        "100|7|-|yes\n";
    ReadOptions opt;
    opt.delimiter = '|';
    opt.null_tokens = {"-"};
    opt.dtypes = {{"code", DType::String}, {"price", DType::Double}};
    const auto df = must_read_text(text, opt);
    EXPECT_EQ(df.dtypes(), (std::vector{DType::String, DType::Int64,
                                        DType::Double, DType::String}));
    EXPECT_EQ((column_of<std::string>(df, "code"))[0], OptS{"007"});
    EXPECT_TRUE(column_of<std::int64_t>(df, "qty").is_null(1));
    EXPECT_EQ((column_of<double>(df, "price"))[1], OptD{2.0});
    EXPECT_TRUE(column_of<double>(df, "price").is_null(2));
    EXPECT_EQ(column_of<std::int64_t>(df, "qty").sum(), 12);
}

TEST(WorkflowEndToEndTest, ErrorsSurfaceThroughWholePipeline) {
    {
        const TempCsv f("a,b\n1,2\n3\n");
        const auto r = CSVReader::read(f.path());
        ASSERT_FALSE(r.has_value());
        EXPECT_EQ(r.error().kind, Error::Kind::RaggedRow);
        EXPECT_EQ(r.error().row, std::optional<std::size_t>{1});
    }
    {
        ReadOptions opt;
        opt.dtypes = {{"b", DType::Int64}};
        const TempCsv f("a,b\n1,2\n3,x\n");
        const auto r = CSVReader::read(f.path(), opt);
        ASSERT_FALSE(r.has_value());
        EXPECT_EQ(r.error().kind, Error::Kind::TypeMismatch);
        EXPECT_EQ(r.error().row, std::optional<std::size_t>{1});
    }
}

enum class Kind : std::uint8_t { Int, Dbl, Bool, Str };

struct Generated {
    std::string text;
    ReadOptions options;
    DataFrame expected;
    std::vector<Kind> kinds;
    std::vector<std::vector<OptI>> ints;
};

class TableGenerator {
public:
    explicit TableGenerator(const std::uint32_t seed) : gen_(seed) {}

    Generated make(const std::size_t max_rows, const bool vary_format) {
        Generated g;
        const std::array delimiters{',', ';', '\t', '|'};
        const std::array endings{"\n"s, "\r\n"s, "\r"s};
        const char delim = vary_format ? delimiters[pick(4)] : ',';
        const auto& ending = vary_format ? endings[pick(3)] : endings[0];
        const bool header = vary_format ? chance(0.8) : true;
        const bool bom = vary_format && chance(0.3);
        const bool trailing = !vary_format || chance(0.7);
        g.options.delimiter = delim;
        g.options.has_header = header;
        g.options.infer_rows = std::array<std::size_t, 3>{0, 1, 7}[pick(3)];

        const std::size_t ncols = 1 + pick(6);
        std::size_t nrows = pick(max_rows + 1);
        if (!header && nrows == 0) nrows = 1;
        const double null_rate = std::array{0.0, 0.1, 0.4, 1.0}[pick(4)];

        Names names;
        for (std::size_t c = 0; c < ncols; ++c) {
            g.kinds.push_back(static_cast<Kind>(pick(4)));
            names.push_back(
                header ? std::format("c{}{}", c, chance(0.2) ? ", odd" : "")
                       : std::to_string(c));
        }

        std::vector<std::vector<std::string>> cells(
            nrows, std::vector<std::string>(ncols));
        std::vector<AnyColumn> columns;
        g.ints.resize(ncols);
        for (std::size_t c = 0; c < ncols; ++c) {
            std::vector<OptI> iv;
            std::vector<OptD> dv;
            std::vector<OptB> bv;
            std::vector<OptS> sv;
            bool any = false;
            for (std::size_t r = 0; r < nrows; ++r) {
                if (chance(null_rate)) {
                    cells[r][c] = null_text();
                    iv.emplace_back();
                    dv.emplace_back();
                    bv.emplace_back();
                    sv.emplace_back();
                    continue;
                }
                any = true;
                switch (g.kinds[c]) {
                    case Kind::Int: {
                        const auto v = int_value();
                        iv.emplace_back(v);
                        cells[r][c] = chance(0.1) ? std::format(" {} ", v)
                                                  : std::to_string(v);
                        break;
                    }
                    case Kind::Dbl: {
                        const auto v = double_value();
                        dv.emplace_back(v);
                        cells[r][c] = std::format("{}", v);
                        break;
                    }
                    case Kind::Bool: {
                        const bool v = chance(0.5);
                        bv.emplace_back(v);
                        const std::array t{"true", "True", "TRUE"};
                        const std::array f{"false", "False", "FALSE"};
                        cells[r][c] = v ? t[pick(3)] : f[pick(3)];
                        break;
                    }
                    case Kind::Str: {
                        auto v = string_value();
                        cells[r][c] = v;
                        sv.emplace_back(std::move(v));
                        break;
                    }
                }
            }
            if (!any || g.kinds[c] == Kind::Str) {
                if (!any) sv.assign(nrows, std::nullopt);
                columns.emplace_back(StrCol(names[c], std::move(sv)));
            } else if (g.kinds[c] == Kind::Int) {
                g.ints[c] = iv;
                columns.emplace_back(IntCol(names[c], std::move(iv)));
            } else if (g.kinds[c] == Kind::Dbl) {
                columns.emplace_back(DblCol(names[c], std::move(dv)));
            } else {
                columns.emplace_back(BoolCol(names[c], std::move(bv)));
            }
        }
        g.expected = DataFrame(std::move(columns));

        if (bom) g.text += "\xEF\xBB\xBF";
        const auto emit = [&](const std::vector<std::string>& fields) {
            for (std::size_t i = 0; i < fields.size(); ++i) {
                if (i) g.text += delim;
                const auto& f = fields[i];
                const bool must =
                    f.find_first_of(std::string{'"', '\n', '\r', delim}) !=
                        std::string::npos ||
                    (ncols == 1 && f.empty());
                g.text += must || chance(0.15) ? quote(f) : f;
            }
        };
        if (header) {
            emit(names);
            if (nrows > 0 || trailing) g.text += ending;
        }
        for (std::size_t r = 0; r < nrows; ++r) {
            emit(cells[r]);
            if (r + 1 < nrows || trailing) g.text += ending;
        }
        return g;
    }

private:
    std::mt19937 gen_;

    std::size_t pick(const std::size_t n) {
        return std::uniform_int_distribution<std::size_t>(0, n - 1)(gen_);
    }

    bool chance(const double p) { return std::bernoulli_distribution(p)(gen_); }

    std::int64_t int_value() {
        return std::uniform_int_distribution<std::int64_t>(
            -1'000'000'000'000, 1'000'000'000'000)(gen_);
    }

    double double_value() {
        const auto whole = std::uniform_int_distribution<std::int64_t>(
            -1'000'000, 1'000'000)(gen_);
        const std::array fractions{0.5, 0.25, 0.75, 0.125, 0.0625};
        return static_cast<double>(whole) + fractions[pick(fractions.size())];
    }

    std::string null_text() {
        const std::array tokens{"",    "NA",   "N/A",  "NaN",
                                "nan", "null", "NULL", " NA "};
        return tokens[pick(tokens.size())];
    }

    std::string string_value() {
        const std::array pool{"plain",
                              "with,comma",
                              "with;semi",
                              "tab\there",
                              "pipe|bar",
                              "quote\"inside",
                              "\"fully quoted\"",
                              "multi\nline",
                              "crlf\r\nline",
                              "lone\rcr",
                              "caf\xC3\xA9 \xE4\xB8\x96\xE7\x95\x8C",
                              "  padded  ",
                              "trueish",
                              "NA_value",
                              "1st place",
                              "x"};
        std::string s = pool[pick(pool.size())];
        if (chance(0.3)) s += std::to_string(pick(1000));
        return s;
    }
};

class RandomRoundTripTest : public ::testing::TestWithParam<std::uint32_t> {};

TEST_P(RandomRoundTripTest, ReadMatchesGeneratedTable) {
    TableGenerator gen(GetParam());
    const auto g = gen.make(120, true);
    SCOPED_TRACE(::testing::Message()
                 << "delimiter=" << static_cast<int>(g.options.delimiter)
                 << " header=" << g.options.has_header
                 << " infer_rows=" << g.options.infer_rows);
    const auto actual = must_read_text(g.text, g.options);
    EXPECT_TRUE(frames_equal(g.expected, actual));

    auto full = g.options;
    full.infer_rows = 0;
    EXPECT_TRUE(frames_equal(actual, must_read_text(g.text, full)));
}

TEST_P(RandomRoundTripTest, StatsAndFiltersMatchReference) {
    TableGenerator gen(GetParam());
    const auto g = gen.make(120, false);
    const auto df = must_read_text(g.text, g.options);
    ASSERT_TRUE(frames_equal(g.expected, df));

    for (std::size_t c = 0; c < g.kinds.size(); ++c) {
        const auto& name = df.columns()[c];
        const auto* ints = df.get<std::int64_t>(name);
        if (!ints) continue;
        std::int64_t sum = 0;
        std::size_t count = 0;
        std::size_t positive = 0;
        std::optional<std::int64_t> lo;
        std::optional<std::int64_t> hi;
        for (const auto& v : g.ints[c]) {
            if (!v) continue;
            sum += *v;
            ++count;
            if (*v > 0) ++positive;
            lo = lo ? std::min(*lo, *v) : *v;
            hi = hi ? std::max(*hi, *v) : *v;
        }
        EXPECT_EQ(ints->sum(), sum) << name;
        EXPECT_EQ(ints->count(), count) << name;
        EXPECT_EQ(ints->min(), lo) << name;
        EXPECT_EQ(ints->max(), hi) << name;
        EXPECT_EQ(CSVReader::stats::count(*ints), count) << name;
        EXPECT_EQ(df.filter(col(name).cmp_gt(std::int64_t{0})).num_rows(),
                  positive)
            << name;
        EXPECT_EQ(df.filter(!col(name).cmp_gt(std::int64_t{0})).num_rows(),
                  df.num_rows() - positive)
            << name;
    }

    for (const auto& name : df.columns()) {
        EXPECT_EQ(df.filter(col(name).cmp_eq(""s)).num_rows(), 0u) << name;
        EXPECT_EQ(df.filter(!col(name).cmp_eq(""s)).num_rows(), df.num_rows())
            << name;
        if (df.get<double>(name) != nullptr) {
            EXPECT_EQ(df.filter(col(name).cmp_gt(std::int64_t{0})).num_rows(),
                      0u)
                << name;
            EXPECT_EQ(df.filter(col(name).cmp_lt(std::int64_t{0})).num_rows(),
                      0u)
                << name;
        }
    }

    const auto n = df.num_rows();
    const auto k = n / 3;
    const auto head = df.head(k);
    const auto tail = df.tail(n - k);
    EXPECT_EQ(head.num_rows() + tail.num_rows(), n);
    for (const auto& name : df.columns()) {
        std::visit(
            [&]<typename T>(const Column<T>& whole) {
                const auto& h = std::get<Column<T>>(*head.column(name));
                const auto& t = std::get<Column<T>>(*tail.column(name));
                for (std::size_t r = 0; r < n; ++r) {
                    EXPECT_EQ(whole[r], r < k ? h[r] : t[r - k])
                        << name << " row " << r;
                }
                EXPECT_EQ(h.null_count() + t.null_count(), whole.null_count());
            },
            *df.column(name));
    }

    auto reversed = df.columns();
    std::ranges::reverse(reversed);
    const auto selected = df.select(reversed);
    ASSERT_TRUE(selected.has_value());
    EXPECT_EQ(selected->columns(), reversed);
    for (const auto& name : df.columns()) {
        EXPECT_EQ(CSVReader::dtype_of(*selected->column(name)),
                  CSVReader::dtype_of(*df.column(name)));
    }
}

INSTANTIATE_TEST_SUITE_P(Seeds, RandomRoundTripTest,
                         ::testing::Range<std::uint32_t>(1, 151));

TEST(FormatEquivalenceTest, SameTableInEveryFormatReadsIdentically) {
    TableGenerator gen(4242);
    const auto base = gen.make(60, false);
    const auto reference = must_read_text(base.text, base.options);
    ASSERT_TRUE(frames_equal(base.expected, reference));

    const TempCsv source(base.text);
    CSVParser<','> rows_reader(source.path());
    std::vector<std::vector<std::string>> rows;
    rows.push_back(rows_reader.headers());
    while (const auto row = rows_reader.read_row())
        rows.emplace_back(row->raw_fields().begin(), row->raw_fields().end());

    for (const char delim : {',', ';', '\t', '|'}) {
        for (const std::string ending : {"\n", "\r\n", "\r"}) {
            for (const bool bom : {false, true}) {
                std::string text = bom ? "\xEF\xBB\xBF" : "";
                for (const auto& row : rows) {
                    for (std::size_t i = 0; i < row.size(); ++i) {
                        if (i) text += delim;
                        text += quote(row[i]);
                    }
                    text += ending;
                }
                ReadOptions opt;
                opt.delimiter = delim;
                EXPECT_TRUE(frames_equal(reference, must_read_text(text, opt)))
                    << "delimiter=" << static_cast<int>(delim)
                    << " ending=" << ending.size() << " bom=" << bom;
            }
        }
    }
}

TEST(FuzzEndToEndTest, RandomBytesNeverCrash) {
    std::mt19937 gen(99);
    const std::string alphabet =
        std::string("a1.,;|\t\"\n\r -NAtrue") + '\0' + "\xFF\xEF\xBB\xBF";
    std::uniform_int_distribution<std::size_t> len(0, 200);
    std::uniform_int_distribution<std::size_t> ch(0, alphabet.size() - 1);
    const std::array delimiters{',', ';', '\t', '|'};
    for (int i = 0; i < 1500; ++i) {
        std::string text;
        const auto n = len(gen);
        for (std::size_t k = 0; k < n; ++k) text += alphabet[ch(gen)];

        ReadOptions opt;
        opt.delimiter = delimiters[static_cast<std::size_t>(i) % 4];
        opt.has_header = i % 3 != 0;
        opt.ragged = i % 2 ? RaggedRows::PadWithNull : RaggedRows::Error;
        opt.infer_rows = static_cast<std::size_t>(i % 5);

        const TempCsv f(text);
        const auto r = CSVReader::read(f.path(), opt);
        if (!r) {
            EXPECT_TRUE(r.error().kind == Error::Kind::EmptyFile ||
                        r.error().kind == Error::Kind::RaggedRow)
                << "iteration " << i << ": " << r.error().message;
            continue;
        }
        const auto& df = *r;
        EXPECT_EQ(df.columns().size(), df.num_columns());
        std::set<std::string> unique_names(df.columns().begin(),
                                           df.columns().end());
        EXPECT_EQ(unique_names.size(), df.num_columns()) << "iteration " << i;
        for (const auto& name : df.columns()) {
            EXPECT_FALSE(name.empty());
            const auto* c = df.column(name);
            ASSERT_NE(c, nullptr);
            EXPECT_NE(CSVReader::dtype_of(*c), DType::Null);
            EXPECT_EQ(CSVReader::size_of(*c), df.num_rows());
            std::visit(
                [&](const auto& column) {
                    EXPECT_EQ(column.count() + column.null_count(),
                              column.size());
                },
                *c);
        }
        (void)df.head(3);
        (void)df.tail(3);
        if (df.num_columns() > 0)
            (void)df.filter(col(df.columns()[0]).cmp_eq("a"s));
    }
}

TEST(FuzzEndToEndTest, RandomStructuredRowsNeverCrash) {
    std::mt19937 gen(7);
    const std::array<std::string, 12> fields{
        "1",    "-2",  "3.5",         "true",
        "NA",   "",    "\"q,uoted\"", "\"a\"\"b\"",
        "text", " 4 ", "1e400",       "9223372036854775808"};
    for (int i = 0; i < 400; ++i) {
        const auto ncols = 1 + gen() % 5;
        const auto nrows = gen() % 30;
        std::string text;
        for (std::size_t r = 0; r <= nrows; ++r) {
            const auto width = gen() % 4 == 0 ? 1 + gen() % 6 : ncols;
            for (std::size_t c = 0; c < width; ++c) {
                if (c) text += ',';
                text += r == 0 ? std::format("h{}", c)
                               : fields[gen() % fields.size()];
            }
            text += gen() % 2 ? "\n" : "\r\n";
        }
        for (const auto ragged : {RaggedRows::Error, RaggedRows::PadWithNull}) {
            ReadOptions opt;
            opt.ragged = ragged;
            const TempCsv f(text);
            const auto r = CSVReader::read(f.path(), opt);
            if (!r) {
                EXPECT_EQ(r.error().kind, Error::Kind::RaggedRow);
                EXPECT_TRUE(r.error().row.has_value());
                continue;
            }
            for (const auto& name : r->columns()) {
                EXPECT_EQ(CSVReader::size_of(*r->column(name)), r->num_rows());
            }
        }
    }
}

TEST(ScaleEndToEndTest, FiftyThousandRows) {
    std::string text = "id,group,value,flag,label\n";
    std::int64_t id_sum = 0;
    std::size_t value_nulls = 0;
    std::size_t group_three = 0;
    for (int i = 0; i < 50'000; ++i) {
        id_sum += i;
        const bool null_value = i % 11 == 0;
        value_nulls += null_value;
        group_three += i % 5 == 3;
        text += std::format("{},{},{},{},\"name {}, #{}\"\n", i, i % 5,
                            null_value ? "" : std::format("{}.5", i % 100),
                            i % 2 ? "true" : "false", i, i);
    }
    const auto df = must_read_text(text);
    EXPECT_EQ(df.shape(), (Shape{50'000, 5}));
    EXPECT_EQ(df.dtypes(),
              (std::vector{DType::Int64, DType::Int64, DType::Double,
                           DType::Bool, DType::String}));
    EXPECT_EQ(column_of<std::int64_t>(df, "id").sum(), id_sum);
    EXPECT_EQ(column_of<double>(df, "value").null_count(), value_nulls);
    EXPECT_EQ(df.filter(col("group").cmp_eq(3)).num_rows(), group_three);
    const auto last = df.tail(1);
    EXPECT_EQ(column_of<std::string>(last, "label")[0],
              OptS{"name 49999, #49999"});
    EXPECT_EQ(column_of<std::int64_t>(df, "group").unique().size(), 5u);
}

TEST(HousingEndToEndTest, DescribeMatchesReference) {
    const auto d = must_read(dataFile("housing.csv")).describe();
    EXPECT_EQ(d.columns(), (Names{"statistic", "price", "area", "bedrooms",
                                  "bathrooms", "stories", "parking"}));
    const std::vector<std::pair<std::string, std::array<double, 8>>> expected{
        {"price",
         {545, 4766729.247706422, 1870439.6156573922, 1750000, 3430000, 4340000,
          5740000, 13300000}},
        {"area",
         {545, 5150.54128440367, 2170.141022508803, 1650, 3600, 4600, 6360,
          16200}},
        {"bedrooms",
         {545, 2.9651376146788992, 0.7380638605685743, 1, 2, 3, 3, 6}},
        {"bathrooms",
         {545, 1.2862385321100918, 0.5024696160532146, 1, 1, 1, 2, 4}},
        {"stories",
         {545, 1.8055045871559634, 0.8674924629255264, 1, 1, 2, 2, 4}},
        {"parking",
         {545, 0.6935779816513762, 0.8615857504605413, 0, 0, 0, 1, 3}},
    };
    for (const auto& [name, values] : expected) {
        const auto& c = column_of<double>(d, name);
        ASSERT_EQ(c.size(), 8u);
        for (std::size_t r = 0; r < 8; ++r) {
            EXPECT_NEAR(*c[r], values[r], std::abs(values[r]) * 1e-12)
                << name << " row " << r;
        }
    }
}

static std::string to_csv_ok(const DataFrame& df,
                             const CSVReader::WriteOptions& opt = {}) {
    auto text = df.to_csv_string(opt);
    EXPECT_TRUE(text.has_value()) << (text ? "" : text.error().message);
    return text ? *text : std::string{};
}

class RandomWriteTest : public ::testing::TestWithParam<std::uint32_t> {};

TEST_P(RandomWriteTest, WriteThenReadGivesSameFrame) {
    TableGenerator gen(GetParam());
    const auto g = gen.make(80, true);
    std::mt19937 pick(GetParam() * 7919u);
    const std::array delimiters{',', ';', '\t', '|'};
    const std::array endings{"\n"s, "\r\n"s, "\r"s};
    const std::array nulls{""s, "NA"s, "null"s, "N/A"s};

    CSVReader::WriteOptions w;
    w.delimiter = delimiters[pick() % 4];
    w.line_terminator = endings[pick() % 3];
    w.null_text = nulls[pick() % 4];
    w.header = pick() % 4 != 0;

    ReadOptions r;
    r.delimiter = w.delimiter;
    r.has_header = w.header;
    SCOPED_TRACE(::testing::Message()
                 << "delimiter=" << static_cast<int>(w.delimiter)
                 << " ending=" << w.line_terminator.size() << " null='"
                 << w.null_text << "' header=" << w.header);

    const auto& expected = g.expected;
    if (expected.num_rows() == 0 && !w.header) {
        EXPECT_EQ(to_csv_ok(expected, w), "");
        return;
    }
    const auto text = to_csv_ok(expected, w);
    const auto back = must_read_text(text, r);
    if (w.header) {
        EXPECT_TRUE(frames_equal(expected, back));
    } else {
        EXPECT_EQ(back.num_rows(), expected.num_rows());
        EXPECT_EQ(back.dtypes(), expected.dtypes());
    }
    EXPECT_EQ(to_csv_ok(back, w), text);
}

TEST_P(RandomWriteTest, OverridesRestoreAllNullColumnTypes) {
    TableGenerator gen(GetParam() + 100'000);
    const auto g = gen.make(40, false);
    std::vector<AnyColumn> cols;
    for (const auto& name : g.expected.columns())
        cols.push_back(*g.expected.column(name));
    cols.emplace_back(
        IntCol("all_null_int", std::vector<OptI>(g.expected.num_rows())));
    cols.emplace_back(
        BoolCol("all_null_bool", std::vector<OptB>(g.expected.num_rows())));
    const DataFrame df(std::move(cols));

    ReadOptions r;
    for (std::size_t c = 0; c < df.num_columns(); ++c)
        r.dtypes[df.columns()[c]] = df.dtypes()[c];
    EXPECT_TRUE(frames_equal(df, must_read_text(to_csv_ok(df), r)));
}

TEST_P(RandomWriteTest, DisplayKeepsTableShape) {
    TableGenerator gen(GetParam());
    const auto df = gen.make(150, false).expected;
    CSVReader::DisplayOptions opt;
    opt.max_rows = 1 + GetParam() % 70;
    opt.truncated_rows = GetParam() % 12;
    opt.max_columns = GetParam() % 5;
    opt.max_colwidth = GetParam() % 30;
    const auto text = df.to_string(opt);
    if (df.num_rows() == 0) {
        EXPECT_EQ(text.rfind("Empty DataFrame", 0), 0u);
        return;
    }
    std::vector<std::string> lines;
    std::size_t start = 0;
    while (true) {
        const auto end = text.find('\n', start);
        lines.push_back(text.substr(start, end - start));
        if (end == std::string::npos) break;
        start = end + 1;
    }
    const bool cut = lines.back().starts_with('[');
    const auto table = cut ? lines.size() - 2 : lines.size();
    const bool rows_cut =
        opt.max_rows < df.num_rows() && opt.truncated_rows < df.num_rows();
    EXPECT_EQ(table - 1, rows_cut ? opt.truncated_rows + 1 : df.num_rows());
    const auto width = CSVReader::detail::utf8_width(lines[0]);
    for (std::size_t i = 1; i < table; ++i) {
        EXPECT_EQ(CSVReader::detail::utf8_width(lines[i]), width)
            << "line " << i;
    }
    if (cut) {
        EXPECT_EQ(lines.back(), std::format("[{} rows x {} columns]",
                                            df.num_rows(), df.num_columns()));
    }
}

INSTANTIATE_TEST_SUITE_P(Seeds, RandomWriteTest,
                         ::testing::Range<std::uint32_t>(1, 101));

TEST(HousingEndToEndTest, FileRoundTrip) {
    const auto df = must_read(dataFile("housing.csv"));
    const TempCsv out("");
    const auto written = df.to_csv(out.path());
    ASSERT_TRUE(written.has_value()) << written.error().message;
    EXPECT_TRUE(frames_equal(df, must_read(out.path())));

    std::ifstream original(dataFile("housing.csv"), std::ios::binary);
    std::ifstream copy(out.path(), std::ios::binary);
    const std::string a((std::istreambuf_iterator<char>(original)), {});
    const std::string b((std::istreambuf_iterator<char>(copy)), {});
    EXPECT_EQ(a, b);
}

TEST(HousingEndToEndTest, DisplayAndInfo) {
    const auto df = must_read(dataFile("housing.csv"));
    const auto text = df.to_string();
    EXPECT_EQ(std::ranges::count(text, '\n'), 13);
    EXPECT_TRUE(text.ends_with("[545 rows x 13 columns]"));
    const auto info = df.info();
    EXPECT_NE(info.find("Rows: 545, Columns: 13"), std::string::npos);
    EXPECT_NE(info.find("dtypes: int64(6), string(7)"), std::string::npos);
    EXPECT_NE(info.find("12  furnishingstatus  545 non-null    string"),
              std::string::npos);
}

TEST(WorkflowEndToEndTest, ReadFilterDescribeWriteRead) {
    const auto df = must_read(dataFile("housing.csv"));
    const auto picked = df.filter(col("bedrooms").cmp_ge(4))
                            .select({"price", "area", "prefarea"});
    ASSERT_TRUE(picked.has_value());
    const auto summary = picked->describe();
    const auto text = to_csv_ok(summary);
    const auto back = must_read_text(text);
    EXPECT_TRUE(frames_equal(summary, back));
    EXPECT_EQ(column_of<double>(back, "price")[0],
              OptD{static_cast<double>(picked->num_rows())});
}

TEST(WorkflowEndToEndTest, MessyFileSurvivesWriteAndRead) {
    const std::string text =
        "\xEF\xBB\xBF"
        "id,name,notes,score\r\n"
        "1,\"Smith, Anna\",\"Leads \"\"Core\"\" team\",1.5\r\n"
        "2,Bob,\"Multi\r\nline\",NA\r\n"
        "3,\"Chlo\xC3\xA9\",,2\r\n";
    const auto df = must_read_text(text);
    for (const std::string term : {"\n", "\r\n", "\r"}) {
        CSVReader::WriteOptions w;
        w.line_terminator = term;
        EXPECT_TRUE(frames_equal(df, must_read_text(to_csv_ok(df, w))))
            << term.size();
    }
}

static ::testing::AssertionResult same_as_reference(const std::string_view text,
                                                    const ReadOptions& opt) {
    const TempCsv f(text);
    const auto fast = CSVReader::read(f.path(), opt);
    const auto slow = reference::read(f.path(), opt);
    if (fast.has_value() != slow.has_value())
        return ::testing::AssertionFailure()
               << "new "
               << (fast ? "succeeded" : "failed: " + fast.error().message)
               << ", reference "
               << (slow ? "succeeded" : "failed: " + slow.error().message);
    if (!fast) {
        if (fast.error().kind != slow.error().kind)
            return ::testing::AssertionFailure()
                   << "error kinds differ: " << fast.error().message << " vs "
                   << slow.error().message;
        if (fast.error().row != slow.error().row)
            return ::testing::AssertionFailure() << "error rows differ";
        return ::testing::AssertionSuccess();
    }
    if (fast->dtypes() != slow->dtypes())
        return ::testing::AssertionFailure() << "dtypes differ";
    const auto cells = frames_equal(*slow, *fast);
    if (!cells) return cells;
    for (const auto& name : slow->columns()) {
        const auto* a = slow->get<double>(name);
        const auto* b = fast->get<double>(name);
        if (a == nullptr) continue;
        for (std::size_t r = 0; r < a->size(); ++r)
            if ((*a)[r] && std::signbit(*(*a)[r]) != std::signbit(*(*b)[r]))
                return ::testing::AssertionFailure()
                       << "sign of zero differs in '" << name << "' row " << r;
    }
    return ::testing::AssertionSuccess();
}

class ReadEquivalenceTest : public ::testing::TestWithParam<std::uint32_t> {};

TEST_P(ReadEquivalenceTest, RandomTablesInEveryFormat) {
    TableGenerator gen(GetParam() + 50'000);
    auto g = gen.make(100, true);
    std::mt19937 pick(GetParam());
    if (pick() % 3 == 0) g.options.ragged = RaggedRows::PadWithNull;
    if (pick() % 4 == 0) g.options.null_tokens = {"NA", ""};
    if (pick() % 5 == 0) g.options.null_tokens = {};
    if (pick() % 4 == 0 && g.expected.num_columns() > 0) {
        const auto& name =
            g.expected.columns()[pick() % g.expected.num_columns()];
        const std::array types{DType::Bool, DType::Int64, DType::Double,
                               DType::String};
        g.options.dtypes[name] = types[pick() % types.size()];
    }
    EXPECT_TRUE(same_as_reference(g.text, g.options));
}

INSTANTIATE_TEST_SUITE_P(Seeds, ReadEquivalenceTest,
                         ::testing::Range<std::uint32_t>(1, 301));

TEST(ReadEquivalenceEdgeTest, TypeWideningCases) {
    const std::vector<std::string> columns{
        "1\n2\n3\n",
        "1\n2.5\n3\n",
        "1\n-0\n2.5\n",
        "-0\n1\n",
        "-0\n0.5\n",
        "+0\n-0.0\n",
        "1\n9223372036854775808\n",
        "1\n2\nthree\n",
        "true\nfalse\n1\n",
        "1\ntrue\n",
        "2.5\ntrue\n",
        "NA\n\n7\n",
        "NA\nx\n",
        "007\n1.5\n",
        "007\nabc\n",
        " 42 \n1.5\n",
        "1e400\n1\n",
        "1\n1e400\n",
        "inf\n1\n",
    };
    for (const auto& body : columns) {
        EXPECT_TRUE(same_as_reference("x\n" + body, {})) << body;
        ReadOptions sampled;
        sampled.infer_rows = 1;
        EXPECT_TRUE(same_as_reference("x\n" + body, sampled)) << body;
    }
}

TEST(ReadEquivalenceEdgeTest, OverridesAndErrors) {
    const std::vector<std::pair<std::string, std::map<std::string, DType>>>
        cases{
            {"a,b\n1,2\n3,x\n", {{"b", DType::Int64}}},
            {"a,b\n1,2\n3,x\n4\n", {{"b", DType::Int64}}},
            {"a,b\n1,2\n", {{"nope", DType::Int64}}},
            {"a,b\n1,2\n", {{"a", DType::Null}}},
            {"a,b\n1\n", {{"nope", DType::Int64}}},
            {"a,b\nx,y\n", {{"a", DType::Bool}, {"b", DType::Double}}},
            {"a,b\n1,2\n", {{"a", DType::String}, {"b", DType::Double}}},
            {"a,a\n1,2\n", {{"a.1", DType::String}}},
    };
    for (const auto& [text, overrides] : cases) {
        ReadOptions opt;
        for (const auto& [name, type] : overrides) opt.dtypes[name] = type;
        EXPECT_TRUE(same_as_reference(text, opt)) << text;
    }
}

TEST(ReadEquivalenceEdgeTest, StructureCases) {
    const std::vector<std::string> texts{
        "",
        "\n\n",
        "\xEF\xBB\xBF",
        "a,b\n",
        "a,b",
        ",b,\n1,2,3\n",
        "a,a,a.1\n1,2,3\n",
        "a,b\n1,2\n3\n",
        "a,b\n1,2,3\n",
        "a\n\"\"\n\"x\"\n",
        "a,b\r\n1,\"two\r\nlines\"\r\n",
        "a,b\n1,\"open\n",
        "\xEF\xBB\xBF\"id\",name\r1,x\r",
    };
    for (const auto& text : texts) {
        for (const bool header : {true, false}) {
            for (const auto ragged :
                 {RaggedRows::Error, RaggedRows::PadWithNull}) {
                ReadOptions opt;
                opt.has_header = header;
                opt.ragged = ragged;
                EXPECT_TRUE(same_as_reference(text, opt))
                    << "header=" << header << " text=" << text;
            }
        }
    }
}

TEST(ReadEquivalenceEdgeTest, HousingFile) {
    std::ifstream in(dataFile("housing.csv"), std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(in)), {});
    EXPECT_TRUE(same_as_reference(text, {}));
}

TEST(ReadEquivalenceFuzzTest, RandomBytes) {
    std::mt19937 gen(31337);
    const std::string alphabet =
        std::string("a1.-+e,;|\t\"\n\r NAtrufls0") + '\0' + "\xFF\xEF\xBB\xBF";
    std::uniform_int_distribution<std::size_t> len(0, 160);
    std::uniform_int_distribution<std::size_t> ch(0, alphabet.size() - 1);
    const std::array delimiters{',', ';', '\t', '|'};
    for (int i = 0; i < 2500; ++i) {
        std::string text;
        const auto n = len(gen);
        for (std::size_t k = 0; k < n; ++k) text += alphabet[ch(gen)];
        ReadOptions opt;
        opt.delimiter = delimiters[static_cast<std::size_t>(i) % 4];
        opt.has_header = i % 3 != 0;
        opt.ragged = i % 2 ? RaggedRows::PadWithNull : RaggedRows::Error;
        if (i % 7 == 0) opt.null_tokens = {};
        EXPECT_TRUE(same_as_reference(text, opt)) << "iteration " << i;
    }
}

TEST(ReadEquivalenceFuzzTest, RandomTypedCells) {
    std::mt19937 gen(4242);
    const std::array<std::string, 18> cells{
        "1",       "-2",    "0",   "-0",
        "3.5",     "-0.0",  "1e3", "true",
        "TRUE",    "NA",    "",    "x",
        " 4 ",     "1e400", "007", "9223372036854775808",
        "\"q,v\"", "nan"};
    for (int i = 0; i < 1500; ++i) {
        const auto ncols = 1 + gen() % 4;
        const auto nrows = gen() % 25;
        std::string text;
        for (std::size_t c = 0; c < ncols; ++c)
            text += (c ? ",c" : "c") + std::to_string(c);
        text += "\n";
        for (std::size_t r = 0; r < nrows; ++r) {
            const auto width = gen() % 8 == 0 ? 1 + gen() % 5 : ncols;
            for (std::size_t c = 0; c < width; ++c) {
                if (c) text += ',';
                text += cells[gen() % cells.size()];
            }
            text += "\n";
        }
        ReadOptions opt;
        opt.ragged = i % 2 ? RaggedRows::PadWithNull : RaggedRows::Error;
        opt.infer_rows = static_cast<std::size_t>(i % 4);
        if (i % 5 == 0)
            opt.dtypes["c0"] =
                std::array{DType::Bool, DType::Int64, DType::Double,
                           DType::String}[gen() % 4];
        EXPECT_TRUE(same_as_reference(text, opt)) << "iteration " << i << "\n"
                                                  << text;
    }
}

class FastFilterEquivalenceTest
    : public ::testing::TestWithParam<std::uint32_t> {};

static CSVReader::RowPredicate random_leaf(const DataFrame& df,
                                           std::mt19937& gen) {
    const auto ncols = df.num_columns();
    const auto choice = gen() % 10;
    CSVReader::ColumnSelector selector =
        choice == 0   ? CSVReader::col("no such column")
        : choice == 1 ? CSVReader::col_idx(ncols + gen() % 3)
        : choice < 4
            ? CSVReader::col_idx(gen() % std::max<std::size_t>(ncols, 1))
            : CSVReader::col(ncols ? df.columns()[gen() % ncols] : "x");
    std::string sample = "0";
    if (ncols > 0 && df.num_rows() > 0) {
        const auto c = gen() % ncols;
        const auto r = gen() % df.num_rows();
        if (const auto t = CSVReader::cell_text(*df.column(df.columns()[c]), r))
            sample = *t;
    }
    std::int64_t as_int = 0;
    std::from_chars(sample.data(), sample.data() + sample.size(), as_int);
    double as_double = 0.0;
    std::from_chars(sample.data(), sample.data() + sample.size(), as_double);
    const auto op = gen() % 6;
    const auto make = [&](auto value) -> CSVReader::RowPredicate {
        switch (op) {
            case 0:
                return selector.cmp_eq(value);
            case 1:
                return selector.cmp_ne(value);
            case 2:
                return selector.cmp_lt(value);
            case 3:
                return selector.cmp_le(value);
            case 4:
                return selector.cmp_gt(value);
            default:
                return selector.cmp_ge(value);
        }
    };
    switch (gen() % 8) {
        case 0:
            return make(as_int);
        case 1:
            return make(static_cast<int>(as_int % 100000));
        case 2:
            return make(static_cast<unsigned>(as_int < 0 ? -as_int % 1000
                                                         : as_int % 1000));
        case 3:
            return make(as_double);
        case 4:
            return make(static_cast<float>(as_double));
        case 5:
            return make(sample);
        case 6:
            return make(std::string(gen() % 2 ? "true" : "plain"));
        default:
            return make(static_cast<short>(as_int % 30000));
    }
}

static CSVReader::RowPredicate random_predicate(const DataFrame& df,
                                                std::mt19937& gen,
                                                const int depth) {
    if (depth == 0 || gen() % 3 == 0) return random_leaf(df, gen);
    switch (gen() % 3) {
        case 0:
            return random_predicate(df, gen, depth - 1) &&
                   random_predicate(df, gen, depth - 1);
        case 1:
            return random_predicate(df, gen, depth - 1) ||
                   random_predicate(df, gen, depth - 1);
        default:
            return !random_predicate(df, gen, depth - 1);
    }
}

TEST_P(FastFilterEquivalenceTest, RandomPredicatesOnRandomTables) {
    TableGenerator gen(GetParam() + 90'000);
    const auto df = gen.make(120, false).expected;
    std::mt19937 pick(GetParam());
    for (int i = 0; i < 20; ++i) {
        const auto predicate = random_predicate(df, pick, 3);
        ASSERT_TRUE(predicate.is_structured());
        const auto fast = df.filter(predicate);
        const auto slow = df.filter([predicate](const CSVReader::RowView& rv) {
            return predicate(rv);
        });
        EXPECT_TRUE(frames_equal(slow, fast)) << "predicate " << i;
    }
}

INSTANTIATE_TEST_SUITE_P(Seeds, FastFilterEquivalenceTest,
                         ::testing::Range<std::uint32_t>(1, 201));

TEST(HousingEndToEndTest, FastFilterMatchesRowFilter) {
    const auto df = must_read(dataFile("housing.csv"));
    const std::vector<CSVReader::RowPredicate> predicates{
        col("bedrooms").cmp_ge(4) && col("airconditioning").cmp_eq("yes"s),
        col("price").cmp_gt(5'000'000) || col_ct<"prefarea">().cmp_eq("yes"s),
        !col("mainroad").cmp_eq("yes"s),
        col("area").cmp_le(3000.0) &&
            !col("furnishingstatus").cmp_ne("furnished"s),
    };
    for (const auto& p : predicates) {
        const auto fast = df.filter(p);
        const auto slow =
            df.filter([p](const CSVReader::RowView& rv) { return p(rv); });
        EXPECT_TRUE(frames_equal(slow, fast));
    }
}
