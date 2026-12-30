#pragma once

#include <expected>
#include <map>
#include <memory>
#include <string>

#include "ast.hpp"
#include "error.hpp"
#include "types.hpp"

struct TypecheckError final : Error {
    TypecheckError(SourceSpan span, const std::string& message) : Error(span, "{}", message) {}

    void Print() const override {
        PrintDiagnostic("Semantic error: {}", message);
    }
};

// Borrows the AST, which must outlive these annotations.
class TypecheckedProgram {
    friend class TypecheckVisitor;

    const ast::Program& program;
    std::map<const ast::Expression*, types::NumericType> expressionTypes;
    std::map<const ast::Declaration*, types::NumericType> declarationTypes;
    std::map<const ast::Node*, const ast::Declaration*> bindings;

    explicit TypecheckedProgram(const ast::Program& program) : program(program) {}

public:
    const ast::Program& Program() const { return program; }
    types::NumericType TypeOf(const ast::Expression& expression) const;
    types::NumericType DeclaredTypeOf(const ast::Declaration& declaration) const;
    const ast::Declaration& DeclarationOf(const ast::Node& reference) const;
};

class TypecheckVisitor final : public ast::Visitor {
    TypecheckedProgram checked;
    std::map<std::string, const ast::Declaration*> variables;
    using TypeResult = std::expected<types::NumericType, std::unique_ptr<Error>>;
    // ast::Visitor returns void, so this carries each Visit result to its caller.
    TypeResult result = types::NumericType::Int64;

    explicit TypecheckVisitor(const ast::Program& program) : checked(program) {}
    TypeResult Evaluate(const ast::Expression& expression);
    std::expected<void, std::unique_ptr<Error>> CheckStatement(const ast::Statement& statement);
    static std::expected<void, std::unique_ptr<Error>> CheckAssignable(types::NumericType target, types::NumericType source, SourceSpan span);
    static std::unexpected<std::unique_ptr<Error>> Fail(SourceSpan span, const std::string& message);

public:
    static std::expected<TypecheckedProgram, std::unique_ptr<Error>> Check(const ast::Program& program);

    void Visit(const ast::Symbol& expression) override;
    void Visit(const ast::Declaration& statement) override;
    void Visit(const ast::Assignment& statement) override;
    void Visit(const ast::Program& program) override;
    void Visit(const ast::ExpressionStatement& statement) override;
    void Visit(const ast::Integer& expression) override;
    void Visit(const ast::Float& expression) override;
    void Visit(const ast::Unary& expression) override;
    void Visit(const ast::Binary& expression) override;
};
