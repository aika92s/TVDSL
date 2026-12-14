#pragma once

#include "ir.hpp"

#include <filesystem>
#include <string>

namespace project {

void compileJvm(const funnyir::ModuleIR& module, const std::string& className,
                const std::filesystem::path& output, const std::filesystem::path& runtime);

} // namespace project
