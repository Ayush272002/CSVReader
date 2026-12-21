#include <csvreader/csvreader.hpp>
#include <iostream>

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const auto df = CSVReader::read(argv[1]);
    if (!df) return 1;
    std::cout << "csvreader " << CSVREADER_VERSION << ": " << df->num_rows()
              << " rows\n";
    return df->num_rows() > 0 ? 0 : 1;
}
