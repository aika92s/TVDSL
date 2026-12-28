#pragma once

#include "ir.hpp"
#include "sema.hpp"

namespace funnyir {

enum class IRTarget { Interpreter, JVM };

// Генерирует IR только для семантически корректного аннотированного AST.
ModuleIR generate(const funnyparse::Node& program, const funnysema::SemaResult& annotations,
                  IRTarget target = IRTarget::Interpreter);

}  // namespace funnyir
