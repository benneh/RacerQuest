#include "opponent_view.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
int main(int argc, char **argv) {
    try {
        if (argc != 2) throw std::runtime_error("opponent_view_tests oracle");
        std::ifstream input(argv[1]);
        uint32_t flags; int root, selector; unsigned count = 0;
        while (input >> flags >> root >> selector) {
            if (rq::originalOpponentVisible(flags) != bool(root) || root != selector)
                throw std::runtime_error("Original opponent visibility mismatch");
            ++count;
        }
        if (!input.eof() || count != 16) throw std::runtime_error("Incomplete oracle");
        for (int distance : {-1, 0, 75, 100, 101, 102, 1000})
            if (rq::originalOpponentLod(distance) != unsigned(distance >= 101))
                throw std::runtime_error("LOD boundary changed");
        for (int distance : {-1, 0, 100, 101, 1000, 2499, 2500, 10000})
            if (rq::enhancedOpponentLod(distance) != unsigned(distance >= 2500))
                throw std::runtime_error("Enhanced LOD boundary changed");
        std::cout << "PASS 16 original opponent visibility combinations and original/enhanced LOD boundaries\n";
    } catch (const std::exception &e) { std::cerr << e.what() << '\n'; return 1; }
}
