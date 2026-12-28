#pragma once

#include "parser.hpp"

#include <vector>

namespace project {
std::vector<funnyparse::Diagnostic> inferLocals(funnyparse::Node& program);
}
