#include "jvm.hpp"

#include "analysis.hpp"
#include "tools.hpp"

#include <algorithm>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string_view>

namespace project {
namespace {

using funnyir::FunctionIR;
using funnyir::Instruction;
using funnyir::ModuleIR;
using funnyir::Op;
using funnyir::Operand;

constexpr std::string_view sourceClass = "$FunnyModule";

// Сопоставляет тип значения Funny с типом в служебном Java-коде.
std::string javaType(const std::string& type) {
    return type == "int[]" ? "ImmutableIntArray" : "int";
}

class JavaEmitter {
public:
    // Назначает функциям служебные имена для компиляции через javac.
    explicit JavaEmitter(const ModuleIR& module) : module_(module) {
        for (std::size_t i = 0; i < module.functions.size(); ++i)
            methods_.emplace(module.functions[i].name, "$f" + std::to_string(i));
    }

    // Формирует Java-класс со статическим методом для каждой функции.
    std::string source() {
        out_ << "public final class " << sourceClass << " {\n"
             << "  private " << sourceClass << "() {}\n";
        for (const auto& function : module_.functions) method(function);
        out_ << "}\n";
        return out_.str();
    }

    // Сопоставляет служебные имена с именами, которые получит JVM-класс.
    std::map<std::string, std::string> exportedNames(const std::string& className) const {
        std::map<std::string, std::string> names{{std::string(sourceClass), className}};
        for (const auto& [exported, internal] : methods_) names.emplace(internal, exported);
        return names;
    }

private:
    const ModuleIR& module_;
    std::ostringstream out_;
    std::map<std::string, std::string> methods_;
    std::map<std::string, std::string> symbols_;

    // Возвращает литерал или Java-имя регистра TAC.
    std::string value(const Operand& operand) const {
        return operand.isImmediate() ? std::to_string(operand.value) : symbols_.at(operand.name);
    }

    // Записывает список операндов для вызова или инициализатора массива.
    std::string args(const std::vector<Operand>& operands) const {
        std::string result;
        for (const auto& operand : operands) {
            if (!result.empty()) result += ", ";
            result += value(operand);
        }
        return result;
    }

    // Инициализирует локальные переменные и превращает блоки CFG в ветви switch.
    void method(const FunctionIR& function) {
        symbols_.clear();
        for (const auto& [name, type] : function.types)
            symbols_.emplace(name, "v" + std::to_string(symbols_.size()));

        const bool tuple = function.returns.size() > 1;
        const auto resultType = tuple ? "int[]" : javaType(function.types.at(function.returns[0]));
        out_ << "  public static " << resultType << ' ' << methods_.at(function.name) << '(';
        for (std::size_t i = 0; i < function.params.size(); ++i) {
            const auto& param = function.params[i];
            if (i) out_ << ", ";
            out_ << javaType(function.types.at(param)) << ' ' << symbols_.at(param);
        }
        out_ << ") {\n";
        for (const auto& [name, type] : function.types) {
            if (std::find(function.params.begin(), function.params.end(), name) != function.params.end()) continue;
            out_ << "    " << javaType(type) << ' ' << symbols_.at(name) << " = ";
            if (type != "int[]") out_ << '0';
            else if (!name.empty() && name[0] == '%') out_ << "null";
            else out_ << "ImmutableIntArray.of()";
            out_ << ";\n";
        }
        auto cfg = funnyir::buildCFG(function);
        out_ << "    int pc = 0;\n    while (true) {\n      switch (pc) {\n";
        for (const auto& block : cfg.blocks) {
            out_ << "        case " << block.id << ": {\n";
            for (std::size_t i : block.instructions) instruction(function.code[i], cfg);
            if (!function.code[block.instructions.back()].isTerminator()) {
                if (block.successors.size() != 1) throw std::runtime_error("invalid IR fallthrough");
                out_ << "          pc = " << block.successors[0] << "; break;\n";
            }
            out_ << "        }\n";
        }
        out_ << "        default: throw new IllegalStateException();\n      }\n    }\n  }\n";
    }

    // Переводит одну инструкцию TAC в Java-код внутри базового блока.
    void instruction(const Instruction& in, const funnyir::CFG& cfg) {
        static const std::map<Op, std::string_view> simple{
            {Op::Add, "+"}, {Op::Sub, "-"}, {Op::Mul, "*"}, {Op::Div, "/"},
        };
        static const std::map<Op, std::string_view> compare{
            {Op::Eq, "=="}, {Op::Ne, "!="}, {Op::Lt, "<"}, {Op::Le, "<="}, {Op::Gt, ">"}, {Op::Ge, ">="},
        };
        auto arg = [&](std::size_t i) { return value(in.args.at(i)); };
        auto assign = [&](const std::string& expression) {
            out_ << "          " << value(in.dst.at(0)) << " = " << expression << ";\n";
        };
        if (auto op = simple.find(in.op); op != simple.end()) {
            assign("(" + arg(0) + ") " + std::string(op->second) + " (" + arg(1) + ")");
            return;
        }
        if (auto op = compare.find(in.op); op != compare.end()) {
            assign(arg(0) + " " + std::string(op->second) + " " + arg(1) + " ? 1 : 0");
            return;
        }

        switch (in.op) {
            case Op::Label:
                return;
            case Op::Copy:
                assign(arg(0));
                return;
            case Op::Neg:
                assign("-(" + arg(0) + ")");
                return;
            case Op::Not:
                assign(arg(0) + " == 0 ? 1 : 0");
                return;
            case Op::Load:
                assign(arg(0) + ".get(" + arg(1) + ")");
                return;
            case Op::Store:
                out_ << "          " << arg(0) << " = " << arg(0) << ".with(" << arg(1)
                     << ", " << arg(2) << ");\n";
                return;
            case Op::Call:
                call(in);
                return;
            case Op::Jump:
                out_ << "          pc = " << cfg.labelToBlock.at(in.name) << "; break;\n";
                return;
            case Op::Branch:
                out_ << "          pc = " << arg(0) << " != 0 ? " << cfg.labelToBlock.at(in.name)
                     << " : " << cfg.labelToBlock.at(in.alt) << "; break;\n";
                return;
            case Op::Return:
                out_ << "          return ";
                if (in.args.size() == 1) out_ << arg(0);
                else out_ << "new int[]{" << args(in.args) << '}';
                out_ << ";\n";
                return;
            default:
                throw std::runtime_error("unsupported JVM IR operation " + std::string(funnyir::opName(in.op)));
        }
    }

    // Генерирует вызов и при необходимости распаковывает кортеж результатов.
    void call(const Instruction& in) {
        if (in.name == "length") {
            out_ << "          " << value(in.dst.at(0)) << " = " << value(in.args.at(0))
                 << ".length();\n";
            return;
        }
        const auto invocation = methods_.at(in.name) + "(" + args(in.args) + ")";
        if (in.dst.size() == 1) {
            out_ << "          " << value(in.dst[0]) << " = " << invocation << ";\n";
            return;
        }
        out_ << "          {\n            int[] tuple = " << invocation << ";\n";
        for (std::size_t i = 0; i < in.dst.size(); ++i)
            out_ << "            " << value(in.dst[i]) << " = tuple[" << i << "];\n";
        out_ << "          }\n";
    }
};

// Читает двухбайтовое поле class-файла со старшим байтом первым.
unsigned read16(const std::string& bytes, std::size_t offset) {
    return (static_cast<unsigned char>(bytes.at(offset)) << 8) |
        static_cast<unsigned char>(bytes.at(offset + 1));
}

// В Java исходнике используются служебные имена, чтобы экспортировать в JVM даже Funny-имена
// вроде class и return. В class-файле меняются только соответствующие записи пула констант.
std::string renameExports(const std::string& bytes, const std::map<std::string, std::string>& names) {
    if (bytes.size() < 10 || bytes.compare(0, 4, "\xca\xfe\xba\xbe") != 0)
        throw std::runtime_error("invalid JVM class file");
    std::string result = bytes.substr(0, 10);
    const auto count = read16(bytes, 8);
    std::size_t offset = 10;
    for (unsigned i = 1; i < count; ++i) {
        const auto tag = static_cast<unsigned char>(bytes.at(offset++));
        result += static_cast<char>(tag);
        if (tag == 1) {
            const auto length = read16(bytes, offset);
            offset += 2;
            auto value = bytes.substr(offset, length);
            offset += length;
            if (auto name = names.find(value); name != names.end()) value = name->second;
            if (value.size() > 65535) throw std::runtime_error("JVM name is too long");
            result += static_cast<char>(value.size() >> 8);
            result += static_cast<char>(value.size() & 255);
            result += value;
            continue;
        }
        std::size_t size;
        switch (tag) {
            case 3: case 4: case 9: case 10: case 11: case 12: case 17: case 18: size = 4; break;
            case 5: case 6: size = 8; ++i; break;
            case 7: case 8: case 16: case 19: case 20: size = 2; break;
            case 15: size = 3; break;
            default: throw std::runtime_error("unknown JVM constant-pool tag");
        }
        result.append(bytes, offset, size);
        offset += size;
    }
    result.append(bytes, offset, std::string::npos);
    return result;
}

} // namespace

// Запускает javac во временном каталоге и сохраняет класс с именами из Funny.
void compileJvm(const ModuleIR& module, const std::string& className,
                const std::filesystem::path& output, const std::filesystem::path& runtime) {
    JavaEmitter emitter(module);
    TempDirectory temp;
    const auto source = temp.path() / (std::string(sourceClass) + ".java");
    writeFile(source, emitter.source());
    if (run({"javac", "--release", "8", "-g:none", "-cp", runtime.string(),
             "-d", temp.path().string(), source.string()}) != 0)
        throw std::runtime_error("javac failed");
    auto generated = temp.path() / (std::string(sourceClass) + ".class");
    const auto master = renameExports(readFile(generated), emitter.exportedNames(className));
    std::filesystem::create_directories(output);
    writeFile(output / (className + ".class"), master);
}

} // namespace project
