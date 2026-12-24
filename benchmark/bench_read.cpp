#include <benchmark/benchmark.h>

#include <array>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include "adapters.hpp"

namespace {

    std::filesystem::path data_dir() {
        if (const char* dir = std::getenv("CSVREADER_BENCH_DATA")) return dir;
        return CSVREADER_BENCH_DATA_DIR;
    }

    void register_benchmarks() {
        constexpr std::array sizes{"10MB", "100MB", "1GB"};
        for (const auto* size : sizes) {
            const auto path = data_dir() / std::format("trades_{}.csv", size);
            if (!std::filesystem::exists(path)) continue;
            const auto bytes =
                static_cast<std::int64_t>(std::filesystem::file_size(path));
            for (const auto& lib : bench::libraries()) {
                auto* b = benchmark::RegisterBenchmark(
                    std::format("read_mean_price/{}/{}", size, lib.name),
                    [fn = lib.read_mean_price, file = path.string(),
                     bytes](benchmark::State& state) {
                        for (auto _ : state) {
                            try {
                                benchmark::DoNotOptimize(fn(file));
                            } catch (const std::exception& e) {
                                state.SkipWithError(e.what());
                                break;
                            }
                        }
                        state.SetBytesProcessed(state.iterations() * bytes);
                    });
                b->Unit(benchmark::kMillisecond)->UseRealTime();
                if (bytes > 50 * 1024 * 1024) b->Iterations(3);
            }
        }
    }

    void register_filter_benchmarks() {
        using namespace std::string_literals;
        constexpr std::array sizes{"10MB", "100MB", "1GB"};
        for (const auto* size : sizes) {
            const auto path = data_dir() / std::format("trades_{}.csv", size);
            if (!std::filesystem::exists(path)) continue;
            const auto frame = std::make_shared<CSVReader::DataFrame>(
                CSVReader::read(path.string()).value());
            const auto predicate = CSVReader::col("price").cmp_gt(500.0) &&
                                   CSVReader::col("symbol").cmp_eq("AAPL"s);
            const auto row_by_row = CSVReader::RowPredicate(
                [predicate](const CSVReader::RowView& rv) {
                    return predicate(rv);
                });
            for (const auto& [kind, p] :
                 {std::pair{"typed", predicate},
                  std::pair{"row_by_row", row_by_row}}) {
                auto* b = benchmark::RegisterBenchmark(
                    std::format("filter/{}/{}", size, kind),
                    [frame, p](benchmark::State& state) {
                        std::size_t kept = 0;
                        for (auto _ : state) kept = frame->filter(p).num_rows();
                        state.counters["rows_kept"] = static_cast<double>(kept);
                        state.counters["rows"] =
                            static_cast<double>(frame->num_rows());
                    });
                b->Unit(benchmark::kMillisecond)->UseRealTime();
                if (std::string_view(kind) == "row_by_row" &&
                    std::string_view(size) != "10MB")
                    b->Iterations(1);
            }
        }
    }

}  // namespace

int main(int argc, char** argv) {
    benchmark::Initialize(&argc, argv);
    if (benchmark::ReportUnrecognizedArguments(argc, argv)) return 1;
    register_benchmarks();
    register_filter_benchmarks();
    benchmark::RunSpecifiedBenchmarks();
    benchmark::Shutdown();
    return 0;
}
