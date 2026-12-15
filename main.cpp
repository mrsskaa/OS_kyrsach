#include "graph.h"
#include <charconv>
#include <iostream>
#include <stdexcept>
#include <string_view>

int main(int argc, char** argv) {
    try {
        if (argc != 3)
            throw std::runtime_error("Usage: scheduler file.ini max_jobs");
        std::string_view value(argv[2]);
        int limit = 0;
        auto end = value.data() + value.size();
        auto result = std::from_chars(value.data(), end, limit);
        if (result.ec != std::errc{} || result.ptr != end || limit < 1)
            throw std::runtime_error("max_jobs must be a positive integer");
        run(readGraph(argv[1]), limit);
        std::cout << "DAG OK\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "ERROR: " << e.what() << '\n';
        return 1;
    }
}
