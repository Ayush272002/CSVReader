#include <benchmark/benchmark.h>

#include <array>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <string>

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

}  // namespace

int main(int argc, char** argv) {
    benchmark::Initialize(&argc, argv);
    if (benchmark::ReportUnrecognizedArguments(argc, argv)) return 1;
    register_benchmarks();
    benchmark::RunSpecifiedBenchmarks();
    benchmark::Shutdown();
    return 0;
}
