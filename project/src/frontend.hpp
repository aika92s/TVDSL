#pragma once

#include "parser.hpp"

#include <vector>

namespace funnyparse {
ParseResult parseProjectProgram(const std::string& source, const funnylex::Lexer& lexer, bool courseSyntax);
}

namespace project {
std::vector<funnyparse::Diagnostic> inferLocals(funnyparse::Node& program);
}
