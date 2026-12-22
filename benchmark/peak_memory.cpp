#include <sys/resource.h>

#include <chrono>
#include <cstdio>
#include <exception>
#include <string_view>

#include "adapters.hpp"

int main(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: %s <library> <file.csv>\n", argv[0]);
        return 2;
    }
    const std::string_view name = argv[1];
    for (const auto& lib : bench::libraries()) {
        if (lib.name != name) continue;
        try {
            const auto start = std::chrono::steady_clock::now();
            const double mean = lib.read_mean_price(argv[2]);
            const std::chrono::duration<double> elapsed =
                std::chrono::steady_clock::now() - start;
            rusage usage{};
            getrusage(RUSAGE_SELF, &usage);
#ifdef __APPLE__
            const long long peak_bytes = usage.ru_maxrss;
#else
            const long long peak_bytes =
                static_cast<long long>(usage.ru_maxrss) * 1024;
#endif
            std::printf(
                "{\"library\": \"%s\", \"seconds\": %.6f, \"peak_bytes\": "
                "%lld, "
                "\"mean\": %.10f}\n",
                argv[1], elapsed.count(), peak_bytes, mean);
            return 0;
        } catch (const std::exception& e) {
            std::printf("{\"library\": \"%s\", \"error\": \"%s\"}\n", argv[1],
                        e.what());
            return 1;
        }
    }
    std::fprintf(stderr, "unknown library '%s'\n", argv[1]);
    return 2;
}
