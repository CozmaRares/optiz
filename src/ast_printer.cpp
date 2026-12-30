#include "ast_printer.hpp"

#include <cassert>
#include <ostream>

const char* Symbol(ast::UnaryOperator op) {
    switch (op) {
        case ast::UnaryOperator::Plus:
            return "+";
        case ast::UnaryOperator::Negate:
            return "-";
        default: {
            assert(false && "Unknown unary operator");
            __builtin_unreachable();
        }
    }
}

const char* Symbol(ast::BinaryOperator op) {
    switch (op) {
        case ast::BinaryOperator::Add:
            return "+";
        case ast::BinaryOperator::Subtract:
            return "-";
        case ast::BinaryOperator::Multiply:
            return "*";
        case ast::BinaryOperator::Divide:
            return "/";
        case ast::BinaryOperator::Remainder:
            return "%";
        default: {
            assert(false && "Unknown binary operator");
            __builtin_unreachable();
        }
    }
}

void AstPrinter::Print(const ast::Node& node) {
    node.Accept(*this);
}

void AstPrinter::Visit(const ast::Integer& expression) {
    outputStream << expression.Value();
}

void AstPrinter::Visit(const ast::Float& expression) {
    outputStream << expression.Value();
}

void AstPrinter::Visit(const ast::Unary& expression) {
    outputStream << '(' << Symbol(expression.Operator().value) << ' ';
    expression.Operand().Accept(*this);
    outputStream << ')';
}

void AstPrinter::Visit(const ast::Binary& expression) {
    outputStream << '(';
    expression.Left().Accept(*this);
    outputStream << ' ' << Symbol(expression.Operator().value) << ' ';
    expression.Right().Accept(*this);
    outputStream << ')';
}

void AstPrinter::Visit(const ast::Symbol& expression) {
    outputStream << expression.Name();
}

void AstPrinter::Visit(const ast::Declaration& statement) {
    outputStream << (statement.Constant() ? "const " : "let ") << statement.Identifier().value << ": " << statement.Type().value;
    if (const auto* initializer = statement.Initializer()) {
        outputStream << " = ";
        Print(*initializer);
    }
    outputStream << ';';
}

void AstPrinter::Visit(const ast::Assignment& statement) {
    outputStream << statement.Identifier().value << " = ";
    Print(statement.Operand());
    outputStream << ';';
}

void AstPrinter::Visit(const ast::ExpressionStatement& statement) {
    Print(statement.Value());
    outputStream << ';';
}

void AstPrinter::Visit(const ast::Program& program) {
    for (const auto& statement : program.Statements()) {
        Print(statement);
        outputStream << '\n';
    }
}
