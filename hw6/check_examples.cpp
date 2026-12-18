#include "funnylex.hpp"
#include "generator.hpp"
#include "interpreter.hpp"
#include "parser.hpp"
#include "sema.hpp"

#include <cstdint>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <string>
#include <vector>

using Integer = std::int32_t;
using Values = std::vector<funnyir::Value>;

void checkContract(const std::string& name, const Values& args, bool pre, bool post) {
    if (pre == post) return;
    std::cerr << name << '(';
    for (std::size_t i = 0; i < args.size(); ++i) {
        if (i != 0) std::cerr << ", ";
        std::cerr << std::get<Integer>(args[i]);
    }
    std::cerr << "): P=" << pre << ", Q=" << post << '\n';
    throw std::runtime_error("contract expectation failed");
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    try {
        std::ifstream input(argv[1]);
        if (!input) throw std::runtime_error("cannot open extracted Funny examples");
        const std::string source{std::istreambuf_iterator<char>(input), {}};
        funnylex::Lexer lexer(funnylex::buildMinimalDFA(
            funnylex::loadTokenDefs("lexer/data/tokens.txt")));
        auto parsed = funnyparse::parseProgram(source, lexer);
        if (!parsed.ok()) {
            for (const auto& error : parsed.errors)
                std::cerr << funnyparse::formatDiagnostic(source, error, argv[1]);
            return 1;
        }
        auto checked = funnysema::analyze(*parsed.ast);
        if (!checked.ok()) {
            for (const auto& error : checked.errors)
                std::cerr << funnyparse::formatDiagnostic(source, error, argv[1]);
            return 1;
        }
        auto module = funnyir::generate(*parsed.ast, checked);

        constexpr Integer low = std::numeric_limits<Integer>::min();
        constexpr Integer high = std::numeric_limits<Integer>::max();
        const std::vector<Integer> scalars{low, low + 1, -7, -1, 0, 1, 7, high};
        const std::vector<Integer> digit_inputs{low, -1, 0, 1, 9, 10, 101, 503, 12000, high};
        const std::vector<Integer> gcd_inputs{1, 2, 3, 6, 12, 18, 35, 1001};

        for (Integer a : scalars) {
            for (Integer b : scalars) {
                const Values args{a, b};
                auto values = funnyir::execute(module, "max2", args);
                Integer r = std::get<Integer>(values.at(0));
                checkContract("max2", args, true, r >= a && r >= b && (r == a || r == b));
            }
        }
        std::cout << "max2: " << scalars.size() * scalars.size() << " PASS\n";

        for (Integer a : scalars) {
            const Values args{a};
            auto values = funnyir::execute(module, "abs32", args);
            Integer r = std::get<Integer>(values.at(0));
            Integer negated = a == low ? low : -a;
            checkContract("abs32", args, a != low, r >= 0 && (r == a || r == negated));
        }
        std::cout << "abs32: " << scalars.size() << " PASS\n";

        for (Integer n : digit_inputs) {
            const Values args{n};
            auto values = funnyir::execute(module, "sumDigits", args);
            Integer expected = 0;
            if (n >= 0) {
                for (char digit : std::to_string(n))
                    expected += digit - '0';
            }
            checkContract("sumDigits", args, n >= 0,
                          n >= 0 && std::get<Integer>(values.at(0)) == expected);
        }
        std::cout << "sumDigits: " << digit_inputs.size() << " PASS\n";

        for (Integer a : gcd_inputs) {
            for (Integer b : gcd_inputs) {
                const Values args{a, b};
                auto values = funnyir::execute(module, "gcdSub", args);
                Integer r = std::get<Integer>(values.at(0));
                checkContract("gcdSub", args, true, r == std::gcd(a, b));
            }
        }
        std::cout << "gcdSub: " << gcd_inputs.size() * gcd_inputs.size() << " PASS\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
