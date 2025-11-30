#pragma once

#include <functional>
#include <iostream>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "column.hpp"
#include "dataframe.hpp"
#include "parser.hpp"
#include "row.hpp"
#include "stats.hpp"
#include "utils.hpp"

namespace CSVReader {
    inline DataFrame read(std::string_view fileName, char delimiter = ',') {
        CSVParser parser(fileName, delimiter);
        return DataFrame(parser);
    }
}  // namespace CSVReader