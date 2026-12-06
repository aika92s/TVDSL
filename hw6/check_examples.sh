#!/usr/bin/env bash
set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
cd "$root"
temp_dir=$(mktemp -d)
trap 'rm -rf -- "$temp_dir"' EXIT

awk '
    /^~~~funny$/ { code = 1; next }
    /^~~~$/ && code { code = 0; print ""; next }
    code { print }
' hw6/REPORT_HW6.md > "$temp_dir/examples.fn"

cat > "$temp_dir/check.cpp" <<'CPP'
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
        const std::vector<Integer> counters{low, -7, -1, 0, 1, 2, 3, 10, 11, 1000, 1001};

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

        for (Integer n : counters) {
            const Values args{n};
            auto values = funnyir::execute(module, "countup", args);
            checkContract("countup", args, n >= 0, std::get<Integer>(values.at(0)) == n);
        }
        std::cout << "countup: " << counters.size() << " PASS\n";

        for (Integer n : counters) {
            const Values args{n};
            auto values = funnyir::execute(module, "split2", args);
            Integer q = std::get<Integer>(values.at(0));
            Integer r = std::get<Integer>(values.at(1));
            const bool post = q == n / 2 && r >= 0 && r < 2 &&
                              static_cast<std::int64_t>(n) == 2LL * q + r;
            checkContract("split2", args, n >= 0, post);
        }
        std::cout << "split2: " << counters.size() << " PASS\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
CPP

"${CXX:-g++}" -std=c++17 -O2 -Wall -Wextra -pedantic \
    -Ilexer/src -Iparser/src -Isema/src -Iir/src \
    "$temp_dir/check.cpp" lexer/src/funnylex.cpp parser/src/ast.cpp \
    parser/src/parser.cpp sema/src/sema.cpp ir/src/ir.cpp \
    ir/src/generator.cpp ir/src/interpreter.cpp -o "$temp_dir/check"

"$temp_dir/check" "$temp_dir/examples.fn"
