#include <csvreader/csvreader.hpp>
#include <iostream>
#include <string>

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "usage: " << argv[0] << " <file.csv>\n";
        return 2;
    }

    const auto df = CSVReader::read(argv[1]);
    if (!df) {
        std::cerr << "error: " << df.error().message << '\n';
        return 1;
    }

    std::cout << "csvreader " << CSVREADER_VERSION << "\n\n"
              << *df << "\n\n"
              << df->info() << "\n\n"
              << df->describe() << '\n';
    return 0;
}
