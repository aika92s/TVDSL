#include "frontend.hpp"

#include <map>
#include <string>

namespace project {
namespace {

using funnyparse::Kind;
using funnyparse::Node;
using Types = std::map<std::string, std::string>;
using Returns = std::map<std::string, std::vector<std::string>>;

// Определяет тип выражения по известным типам переменных и сигнатурам функций.
std::string valueType(const Node& expr, const Types& types, const Returns& returns) {
    switch (expr.kind) {
        case Kind::Number:
        case Kind::Neg:
        case Kind::Binary:
        case Kind::Index:
            return "int";
        case Kind::Var: {
            auto known = types.find(expr.text);
            return known != types.end() ? known->second : "";
        }
        case Kind::Call: {
            if (expr.text == "length") return "int";
            auto call = returns.find(expr.text);
            return call != returns.end() && call->second.size() == 1 ? call->second[0] : "";
        }
        default:
            return "";
    }
}

class LocalInference {
public:
    // Собирает параметры, результаты и явные локальные объявления функции.
    LocalInference(Node& function, const Returns& returns) : function_(function), returns_(returns) {
        for (auto& part : function.kids) {
            if (part->kind == Kind::Locals) locals_ = part.get();
            if (part->kind != Kind::Params && part->kind != Kind::Returns && part->kind != Kind::Locals)
                continue;
            for (const auto& decl : part->kids)
                slots_.emplace(decl->text, decl.get());
        }
    }

    // Уточняет типы до сходимости и записывает их в объявления AST.
    void run(std::vector<funnyparse::Diagnostic>& errors) {
        collect(*function_.kids.back());
        Types types;
        for (const auto& [name, decl] : slots_) types.emplace(name, decl->extra);
        bool changed;
        do {
            changed = false;
            for (const auto& candidate : candidates_) {
                auto& slot = types.at(candidate.name);
                if (!slot.empty()) continue;
                slot = candidate.type.empty() ? valueType(*candidate.value, types, returns_) : candidate.type;
                changed |= !slot.empty();
            }
        } while (changed);

        if (!locals_) return;
        for (const auto& decl : locals_->kids) {
            if (!decl->extra.empty()) continue;
            decl->extra = types.at(decl->text);
            if (decl->extra.empty()) {
                errors.push_back({decl->line, decl->col, "cannot infer type of local '" + decl->text + "'"});
                decl->extra = "int"; // Для дальнейшей диагностики семантики.
            }
        }
    }

private:
    struct Candidate {
        std::string name;
        const Node* value;
        std::string type;
    };

    Node& function_;
    const Returns& returns_;
    Node* locals_ = nullptr;
    std::map<std::string, Node*> slots_;
    std::vector<Candidate> candidates_;

    // Добавляет неявное объявление и запоминает, откуда взять тип присваивания.
    void candidate(const Node& target, const Node* value, const std::string& type = "") {
        if (!slots_.count(target.text)) {
            if (!locals_) {
                auto locals = std::make_unique<Node>(Kind::Locals, "", target.line, target.col);
                locals_ = locals.get();
                function_.kids.insert(function_.kids.end() - 1, std::move(locals));
            }
            auto decl = std::make_unique<Node>(Kind::VarDef, target.text, target.line, target.col);
            slots_.emplace(target.text, decl.get());
            locals_->kids.push_back(std::move(decl));
        }
        if (value || !type.empty()) candidates_.push_back({target.text, value, type});
    }

    // Обходит тело функции и собирает источники типов для целей присваиваний.
    void collect(const Node& statement) {
        switch (statement.kind) {
            case Kind::Assign:
                candidate(statement, statement.kids[0].get());
                break;
            case Kind::ArrayAssign:
                candidate(statement, nullptr, "int[]");
                break;
            case Kind::TupleAssign: {
                const auto& targets = statement.kids[0]->kids;
                auto signature = returns_.find(statement.kids[1]->text);
                if (signature == returns_.end() || signature->second.size() != targets.size()) break;
                for (std::size_t i = 0; i < targets.size(); ++i)
                    candidate(*targets[i], nullptr, signature->second[i]);
                break;
            }
            case Kind::Block:
                for (const auto& child : statement.kids) collect(*child);
                break;
            case Kind::If:
                for (std::size_t i = 1; i < statement.kids.size(); ++i) collect(*statement.kids[i]);
                break;
            case Kind::While:
                collect(*statement.kids.back());
                break;
            default:
                break;
        }
    }
};

} // namespace

// Собирает сигнатуры модуля и запускает вывод локальных типов в каждой функции.
std::vector<funnyparse::Diagnostic> inferLocals(Node& program) {
    Returns returns;
    for (const auto& definition : program.kids) {
        auto list = definition->find(Kind::Returns);
        if (!list) continue;
        auto& types = returns[definition->text];
        for (const auto& decl : list->kids) types.push_back(decl->extra);
    }
    std::vector<funnyparse::Diagnostic> errors;
    for (const auto& definition : program.kids)
        if (definition->kind == Kind::Function) LocalInference(*definition, returns).run(errors);
    return errors;
}

} // namespace project
