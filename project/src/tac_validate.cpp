#include "tools.hpp"

#include <charconv>
#include <cstdint>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

using Symbols = std::map<std::string, std::string>;

// Проверяет имя регистра в текстовом блоке TAC.
bool registerName(std::string_view word) {
    if (word.empty()) return false;
    auto first = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; };
    if (!first(word[0])) return false;
    for (char c : word)
        if (!first(c) && !(c >= '0' && c <= '9')) return false;
    return true;
}

// Кодирует константу, текущую версию регистра или общий вход обоих блоков.
std::string value(const std::string& token, const Symbols& registers, Symbols& inputs) {
    std::int32_t number = 0;
    auto parsed = std::from_chars(token.data(), token.data() + token.size(), number);
    if (parsed.ec == std::errc{} && parsed.ptr == token.data() + token.size())
        return "(_ bv" + std::to_string(static_cast<std::uint32_t>(number)) + " 32)";
    if (!registerName(token)) throw std::runtime_error("invalid operand " + token);
    if (auto local = registers.find(token); local != registers.end()) return local->second;
    return inputs.emplace(token, "input" + std::to_string(inputs.size())).first->second;
}

struct Block {
    std::string definitions;
    std::string result;
};

// Символически выполняет блок и записывает выражение его результата в SMT-LIB.
Block translate(const std::string& file, std::string_view prefix, Symbols& inputs) {
    Block block;
    Symbols registers;
    std::istringstream lines(project::readFile(file));
    std::size_t lineNumber = 0, instruction = 0;
    for (std::string line; std::getline(lines, line);) {
        ++lineNumber;
        line = line.substr(0, line.find('#'));
        std::istringstream words(line);
        std::vector<std::string> tokens;
        for (std::string word; words >> word;) tokens.push_back(word);
        if (tokens.empty()) continue;
        auto error = [&](const std::string& reason) {
            return std::runtime_error(file + ":" + std::to_string(lineNumber) + ": " + reason);
        };
        if (!block.result.empty()) throw error("unexpected instruction after return");
        const auto& op = tokens[0];
        if (op == "return" && tokens.size() == 2) {
            block.result = value(tokens[1], registers, inputs);
            continue;
        }
        const bool binary = op == "add" || op == "mul";
        if ((!binary && op != "mov") || tokens.size() != (binary ? 4u : 3u) || !registerName(tokens[1]))
            throw error("expected mov dst src, add/mul dst lhs rhs, or return src");
        auto expression = value(tokens[2], registers, inputs);
        if (binary) {
            const auto operation = op == "add" ? "bvadd" : "bvmul";
            expression = "(" + std::string(operation) + " " + expression + " " +
                value(tokens[3], registers, inputs) + ")";
        }
        auto symbol = std::string(prefix) + std::to_string(instruction++);
        block.definitions += "(define-fun " + symbol + " () (_ BitVec 32) " + expression + ")\n";
        registers[tokens[1]] = symbol;
    }
    if (block.result.empty()) throw std::runtime_error(file + ": missing return");
    return block;
}

} // namespace

// Строит запрос на различие результатов и при необходимости запрашивает модель.
int main(int argc, char** argv) {
    const bool model = argc == 4 && std::string_view(argv[1]) == "--model";
    if ((!model && argc != 3) || (argc > 1 && std::string_view(argv[1]) == "--help")) {
        std::cerr << "Usage: tac-validate [--model] before.tac after.tac > check.smt2\n";
        return argc == 2 && std::string_view(argv[1]) == "--help" ? 0 : 2;
    }
    try {
        Symbols inputs;
        const auto before = translate(argv[model ? 2 : 1], "before", inputs);
        const auto after = translate(argv[model ? 3 : 2], "after", inputs);
        std::cout << "(set-logic QF_BV)\n";
        if (model) std::cout << "(set-option :produce-models true)\n";
        for (const auto& [reg, symbol] : inputs)
            std::cout << "; " << reg << "\n(declare-fun " << symbol << " () (_ BitVec 32))\n";
        std::cout << before.definitions << after.definitions << "(assert (distinct "
                  << before.result << ' ' << after.result << "))\n(check-sat)\n";
        if (model) std::cout << "(get-model)\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 2;
    }
}
