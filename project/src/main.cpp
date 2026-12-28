#include "analysis.hpp"
#include "frontend.hpp"
#include "generator.hpp"
#include "jvm.hpp"
#include "optimizer.hpp"
#include "sema.hpp"
#include "tools.hpp"

#include <algorithm>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
using funnyparse::Kind;

struct Options {
    fs::path input;
    fs::path output = ".";
    fs::path runtime = FUNNY_RUNTIME;
    std::string className;
    std::string function = "main";
    std::string emit = "class";
    bool execute = false;
    bool optimize = true;
    bool courseSyntax = false;
    std::vector<std::string> arguments;
};

// Печатает варианты запуска и допустимые флаги компилятора.
void usage(std::ostream& out) {
    out << "Usage: funnyc [options] file.funny [-- arguments for --run]\n"
        << "  --out DIR             output directory for .class\n"
        << "  --class NAME          JVM class name (default: file stem)\n"
        << "  --run                 run the generated class through the JVM\n"
        << "  --function NAME       function for --run and --emit cfg (default: main)\n"
        << "  --emit MODE           class, check, tokens, ast, typed-ast, ir, cfg\n"
        << "  --no-opt              skip IR optimization\n"
        << "  --course-compat       accept extra syntax used in course fixtures\n"
        << "  --runtime JAR         path to funny-runtime.jar\n"
        << "  --help                show this message\n";
}

// Проверяет латинскую букву в имени класса.
bool letter(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

// Проверяют допустимые символы в начале и в остальных позициях имени класса.
bool classStart(char c) { return letter(c) || c == '_' || c == '$'; }
bool classChar(char c) { return classStart(c) || (c >= '0' && c <= '9'); }

// Разбирает параметры компилятора и аргументы вызываемой функции.
Options options(int argc, char** argv) {
    Options opts;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        auto next = [&]() -> std::string {
            if (++i == argc) throw std::runtime_error("missing value for " + arg);
            return argv[i];
        };
        if (arg == "--out") opts.output = next();
        else if (arg == "--class") opts.className = next();
        else if (arg == "--runtime") opts.runtime = next();
        else if (arg == "--function") opts.function = next();
        else if (arg == "--emit") opts.emit = next();
        else if (arg == "--run") opts.execute = true;
        else if (arg == "--no-opt") opts.optimize = false;
        else if (arg == "--course-compat") opts.courseSyntax = true;
        else if (arg == "--") {
            for (++i; i < argc; ++i) opts.arguments.emplace_back(argv[i]);
            break;
        } else if (arg.empty() || arg[0] == '-') throw std::runtime_error("unknown option " + arg);
        else if (opts.input.empty()) opts.input = arg;
        else throw std::runtime_error("unexpected argument " + arg);
    }
    const std::vector<std::string> modes{"class", "check", "tokens", "ast", "typed-ast", "ir", "cfg"};
    if (std::find(modes.begin(), modes.end(), opts.emit) == modes.end())
        throw std::runtime_error("unknown emit mode " + opts.emit);
    if (opts.input.empty()) throw std::runtime_error("input file is required");
    if (opts.execute && opts.emit != "class") throw std::runtime_error("--run requires --emit class");
    if (!opts.execute && !opts.arguments.empty()) throw std::runtime_error("arguments require --run");
    if (opts.className.empty()) {
        opts.className = opts.input.stem().string();
        for (auto& ch : opts.className) if (!classChar(ch)) ch = '_';
        if (opts.className.empty() || !classStart(opts.className[0])) opts.className.insert(0, "_");
    }
    if (!classStart(opts.className[0]) || !std::all_of(opts.className.begin(), opts.className.end(), classChar))
        throw std::runtime_error("invalid JVM class name " + opts.className);
    if (opts.className == "ImmutableIntArray" || opts.className == "FunnyRunner")
        throw std::runtime_error("class name reserved by the runtime: " + opts.className);
    return opts;
}

// Выполняет конвейер до выбранного представления или запуска на JVM.
int compile(const Options& opts) {
    const auto source = project::readFile(opts.input);
    auto definitions = funnylex::loadTokenDefs(FUNNY_TOKENS);
    // В примерах курса есть имена safe_div, is_sorted и другие имена с подчёркиванием.
    if (opts.courseSyntax)
        for (auto& definition : definitions)
            if (definition.name == "IDENT") definition.regex = "[a-zA-Z][a-zA-Z0-9_]*";
    const funnylex::Lexer lexer(funnylex::buildMinimalDFA(definitions));

    if (opts.emit == "tokens") {
        std::cout << funnylex::describeTokens(lexer.tokenize(source)) << '\n';
        return 0;
    }
    auto show = [&](const std::vector<funnyparse::Diagnostic>& errors) {
        for (const auto& error : errors)
            std::cerr << funnyparse::formatDiagnostic(source, error, opts.input.string());
    };
    const auto syntax = opts.courseSyntax ? funnyparse::SyntaxMode::CourseExamples : funnyparse::SyntaxMode::Project;
    auto parsed = funnyparse::parseProgram(source, lexer, syntax);
    if (!parsed.ok()) {
        show(parsed.errors);
        return 1;
    }
    if (opts.emit == "ast") {
        std::cout << funnyparse::dumpJSON(*parsed.ast) << '\n';
        return 0;
    }

    auto inference = project::inferLocals(*parsed.ast);
    auto checked = funnysema::analyze(*parsed.ast, funnysema::LocalTypes::IntAndArray);
    if (!inference.empty() || !checked.ok()) {
        inference.insert(inference.end(), checked.errors.begin(), checked.errors.end());
        std::stable_sort(inference.begin(), inference.end(), [](const auto& a, const auto& b) {
            return a.line != b.line ? a.line < b.line : a.col < b.col;
        });
        show(inference);
        return 1;
    }

    std::vector<funnyparse::Diagnostic> abi;
    for (const auto& definition : parsed.ast->kids) {
        const auto* returns = definition->find(Kind::Returns);
        if (!returns || returns->kids.size() < 2) continue;
        for (const auto& var : returns->kids)
            if (var->extra != "int")
                abi.push_back({var->line, var->col, "JVM int[] tuple requires int return components"});
    }
    if (!abi.empty()) {
        show(abi);
        return 1;
    }

    if (opts.emit == "check") return 0;
    if (opts.emit == "typed-ast") {
        std::cout << funnysema::dumpAnnotatedJSON(*parsed.ast, checked) << '\n';
        return 0;
    }

    auto module = funnyir::generate(*parsed.ast, checked, funnyir::IRTarget::JVM);
    if (opts.optimize) module = funnyir::optimize(module);
    if (opts.emit == "ir") {
        std::cout << funnyir::dumpText(module);
        return 0;
    }
    if (opts.emit == "cfg") {
        const auto* function = module.find(opts.function);
        if (!function) throw std::runtime_error("unknown function " + opts.function);
        std::cout << funnyir::cfgDot(*function, funnyir::buildCFG(*function));
        return 0;
    }

    if (!fs::is_regular_file(opts.runtime)) throw std::runtime_error("cannot find " + opts.runtime.string());
    project::compileJvm(module, opts.className, opts.output, opts.runtime);
    if (!opts.execute) {
        std::cout << (opts.output / (opts.className + ".class")).string() << '\n';
        return 0;
    }
    const std::string classpath = std::string(FUNNY_RUNNER) + ':' +
        opts.runtime.string() + ':' + opts.output.string();
    std::vector<std::string> command{"java", "-Xverify:all", "-cp", classpath, "FunnyRunner",
                                     opts.className, opts.function};
    command.insert(command.end(), opts.arguments.begin(), opts.arguments.end());
    return project::run(command);
}

} // namespace

// Обрабатывает справку и сообщает об ошибках командной строки или инструментов.
int main(int argc, char** argv) {
    if (argc == 2 && std::string(argv[1]) == "--help") {
        usage(std::cout);
        return 0;
    }
    try {
        return compile(options(argc, argv));
    } catch (const std::exception& error) {
        std::cerr << "funnyc: " << error.what() << '\n';
        return 2;
    }
}
