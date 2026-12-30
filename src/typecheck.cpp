#include "typecheck.hpp"

#include <format>
#include <limits>

using types::NumericType;

types::NumericType TypecheckedProgram::TypeOf(const ast::Expression& expression) const {
    return expressionTypes.at(&expression);
}

types::NumericType TypecheckedProgram::DeclaredTypeOf(const ast::Declaration& declaration) const {
    return declarationTypes.at(&declaration);
}

const ast::Declaration& TypecheckedProgram::DeclarationOf(const ast::Node& reference) const {
    return *bindings.at(&reference);
}

std::expected<TypecheckedProgram, std::unique_ptr<Error>> TypecheckVisitor::Check(const ast::Program& program) {
    TypecheckVisitor visitor(program);
    program.Accept(visitor);
    if (!visitor.result)
        return std::unexpected(std::move(visitor.result.error()));
    return std::move(visitor.checked);
}

TypecheckVisitor::TypeResult TypecheckVisitor::Evaluate(const ast::Expression& expression) {
    expression.Accept(*this);
    if (result)
        checked.expressionTypes.emplace(&expression, *result);
    return std::move(result);
}

std::expected<void, std::unique_ptr<Error>> TypecheckVisitor::CheckStatement(const ast::Statement& statement) {
    statement.Accept(*this);
    if (!result)
        return std::unexpected(std::move(result.error()));
    return {};
}

std::expected<void, std::unique_ptr<Error>> TypecheckVisitor::CheckAssignable(NumericType target, NumericType source, SourceSpan span) {
    if (!types::CanAssign(target, source))
        return Fail(span, std::format("Cannot assign '{}' to '{}'", types::Name(source), types::Name(target)));
    return {};
}

std::unexpected<std::unique_ptr<Error>> TypecheckVisitor::Fail(SourceSpan span, const std::string& message) {
    return std::unexpected<std::unique_ptr<Error>>(std::make_unique<TypecheckError>(span, message));
}

void TypecheckVisitor::Visit(const ast::Program& program) {
    for (const auto& statement : program.Statements()) {
        auto statementResult = CheckStatement(statement);
        if (!statementResult) {
            result = std::unexpected(std::move(statementResult.error()));
            return;
        }
    }
    result = NumericType::Int64;
}

void TypecheckVisitor::Visit(const ast::ExpressionStatement& statement) {
    result = Evaluate(statement.Value());
}

void TypecheckVisitor::Visit(const ast::Symbol& expression) {
    auto it = variables.find(expression.Name());
    if (it == variables.end()) {
        result = Fail(expression.Span(), "Unknown variable '" + expression.Name() + "'");
        return;
    }
    checked.bindings.emplace(&expression, it->second);
    result = checked.DeclaredTypeOf(*it->second);
}

void TypecheckVisitor::Visit(const ast::Declaration& statement) {
    if (variables.contains(statement.Identifier().value)) {
        result = Fail(statement.Identifier().span, "Variable already declared: '" + statement.Identifier().value + "'");
        return;
    }
    auto type = types::ResolveNumericType(statement.Type().value);
    if (!type) {
        result = Fail(statement.Type().span, "Unknown type '" + statement.Type().value + "'");
        return;
    }
    if (const auto* initializer = statement.Initializer()) {
        auto initializerType = Evaluate(*initializer);
        if (!initializerType) {
            result = std::unexpected(std::move(initializerType.error()));
            return;
        }
        auto compatible = CheckAssignable(*type, *initializerType, initializer->Span());
        if (!compatible) {
            result = std::unexpected(std::move(compatible.error()));
            return;
        }
    }
    checked.declarationTypes.emplace(&statement, *type);
    variables.emplace(statement.Identifier().value, &statement);
    result = NumericType::Int64;
}

void TypecheckVisitor::Visit(const ast::Assignment& statement) {
    auto it = variables.find(statement.Identifier().value);
    if (it == variables.end()) {
        result = Fail(statement.Identifier().span, "Unknown variable '" + statement.Identifier().value + "'");
        return;
    }
    if (it->second->Constant()) {
        result = Fail(statement.Identifier().span, "Cannot assign to const '" + statement.Identifier().value + "'");
        return;
    }
    auto operandType = Evaluate(statement.Operand());
    if (!operandType) {
        result = std::unexpected(std::move(operandType.error()));
        return;
    }
    const auto targetType = checked.DeclaredTypeOf(*it->second);
    auto compatible       = CheckAssignable(targetType, *operandType, statement.Operand().Span());
    if (!compatible) {
        result = std::unexpected(std::move(compatible.error()));
        return;
    }
    checked.bindings.emplace(&statement, it->second);
    result = targetType;
}

void TypecheckVisitor::Visit(const ast::Integer& expression) {
    result = expression.Value() > static_cast<uint64_t>(std::numeric_limits<int64_t>::max()) ? NumericType::Uint64 : NumericType::Int64;
}

void TypecheckVisitor::Visit(const ast::Float&) {
    result = NumericType::Double;
}

void TypecheckVisitor::Visit(const ast::Unary& expression) {
    result = Evaluate(expression.Operand());
}

void TypecheckVisitor::Visit(const ast::Binary& expression) {
    auto left = Evaluate(expression.Left());
    if (!left) {
        result = std::unexpected(std::move(left.error()));
        return;
    }
    auto right = Evaluate(expression.Right());
    if (!right) {
        result = std::unexpected(std::move(right.error()));
        return;
    }
    if (!types::CanAssign(*left, *right)) {
        result = Fail(expression.Operator().span, std::format("Cannot mix '{}' and '{}' in arithmetic", types::Name(*left), types::Name(*right)));
        return;
    }
    result = types::CommonType(*left, *right);
}
