#pragma once

#include <iosfwd>

#include "ast.hpp"

class AstPrinter final : public ast::Visitor {
    std::ostream& outputStream;

public:
    explicit AstPrinter(std::ostream& outputStream) : outputStream(outputStream) {}

    void Print(const ast::Node& node);
    void Visit(const ast::Symbol& expression) override;
    void Visit(const ast::Declaration& expression) override;
    void Visit(const ast::Assignment& expression) override;
    void Visit(const ast::Program& expression) override;
    void Visit(const ast::ExpressionStatement& statement) override;
    void Visit(const ast::Integer& expression) override;
    void Visit(const ast::Float& expression) override;
    void Visit(const ast::Unary& expression) override;
    void Visit(const ast::Binary& expression) override;
};
