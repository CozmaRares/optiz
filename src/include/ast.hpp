#pragma once

#include <cassert>
#include <memory>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

#include "source.hpp"
#include "token.hpp"

namespace ast {
    class Integer;
    class Float;
    class Unary;
    class Binary;
    class Symbol;
    class Declaration;
    class Assignment;
    class ExpressionStatement;
    class Program;

    class Visitor {
    public:
        virtual void Visit(const Integer& expression)            = 0;
        virtual void Visit(const Float& expression)              = 0;
        virtual void Visit(const Unary& expression)              = 0;
        virtual void Visit(const Binary& expression)             = 0;
        virtual void Visit(const Symbol& expression)             = 0;
        virtual void Visit(const Declaration& statement)         = 0;
        virtual void Visit(const Assignment& statement)          = 0;
        virtual void Visit(const ExpressionStatement& statement) = 0;
        virtual void Visit(const Program& program)               = 0;

        virtual ~Visitor() = default;
    };

    class Node {
    public:
        enum class Kind {
            Integer,
            Float,
            Unary,
            Binary,
            Symbol,
            Declaration,
            Assignment,
            ExpressionStatement,
            Program
        };

    private:
        const Kind kind;
        const SourceSpan span;

    public:
        virtual void Accept(Visitor& visitor) const = 0;

        Kind GetKind() const { return kind; }
        const SourceSpan& Span() const { return span; }

        virtual ~Node() = default;

    protected:
        Node(Kind kind, SourceSpan span) : kind(kind), span(span) {}

        template <typename T>
        static const T& Require(const std::unique_ptr<T>& child) {
            assert(child && "Required AST child must not be null");
            return *child;
        }
    };

    class Expression : public Node {
    protected:
        Expression(Kind kind, SourceSpan span) : Node(kind, span) {}

    public:
        static bool classof(const Node* node) {
            switch (node->GetKind()) {
                case Kind::Integer:
                case Kind::Float:
                case Kind::Unary:
                case Kind::Binary:
                case Kind::Symbol:
                    return true;
                default:
                    return false;
            }
        }
    };

    class Statement : public Node {
    protected:
        Statement(Kind kind, SourceSpan span) : Node(kind, span) {}

    public:
        static bool classof(const Node* node) {
            switch (node->GetKind()) {
                case Kind::Declaration:
                case Kind::Assignment:
                case Kind::ExpressionStatement:
                    return true;
                default:
                    return false;
            }
        }
    };

    class Integer final : public Expression {
        const uint64_t value;

    public:
        Integer(const Token& token) : Expression(Kind::Integer, token.span), value(token.GetValue<uint64_t>(Token::Integer)) {}
        void Accept(Visitor& visitor) const override { visitor.Visit(*this); }

        uint64_t Value() const { return value; }

        static bool classof(const Node* node) { return node->GetKind() == Kind::Integer; }
    };

    class Float final : public Expression {
        const double value;

    public:
        Float(const Token& token) : Expression(Kind::Float, token.span), value(token.GetValue<double>(Token::Float)) {}
        void Accept(Visitor& visitor) const override { visitor.Visit(*this); }

        double Value() const { return value; }

        static bool classof(const Node* node) { return node->GetKind() == Kind::Float; }
    };

    enum class UnaryOperator {
        Plus,
        Negate
    };

    class Unary final : public Expression {
        const Spanned<UnaryOperator> op;
        const std::unique_ptr<Expression> operand;

        static UnaryOperator Operator(const Token& token) {
            switch (token.type) {
                case '+':
                    return UnaryOperator::Plus;
                case '-':
                    return UnaryOperator::Negate;
                default:
                    assert(false && "Invalid unary operator token");
                    __builtin_unreachable();
            }
        }

    public:
        Unary(const Token& token, std::unique_ptr<Expression> operand)
            : Expression(Kind::Unary, SourceSpan::FromTo(token.span, Require(operand).Span())),
              op(Operator(token), token.span),
              operand(std::move(operand)) {
        }
        void Accept(Visitor& visitor) const override { visitor.Visit(*this); }

        const Spanned<UnaryOperator>& Operator() const { return op; }
        const Expression& Operand() const { return *operand; }

        static bool classof(const Node* node) { return node->GetKind() == Kind::Unary; }
    };

    enum class BinaryOperator {
        Add,
        Subtract,
        Multiply,
        Divide,
        Remainder
    };

    class Binary final : public Expression {
        const Spanned<BinaryOperator> op;
        const std::unique_ptr<Expression> left;
        const std::unique_ptr<Expression> right;

        static BinaryOperator Operator(const Token& token) {
            switch (token.type) {
                case '+':
                    return BinaryOperator::Add;
                case '-':
                    return BinaryOperator::Subtract;
                case '*':
                    return BinaryOperator::Multiply;
                case '/':
                    return BinaryOperator::Divide;
                case '%':
                    return BinaryOperator::Remainder;
                default:
                    assert(false && "Invalid binary operator token");
                    __builtin_unreachable();
            }
        }

    public:
        Binary(const Token& token, std::unique_ptr<Expression> left, std::unique_ptr<Expression> right)
            : Expression(Kind::Binary, SourceSpan::FromTo(Require(left).Span(), Require(right).Span())),
              op(Operator(token), token.span),
              left(std::move(left)),
              right(std::move(right)) {
        }
        void Accept(Visitor& visitor) const override { visitor.Visit(*this); }

        const Spanned<BinaryOperator> Operator() const { return op; }
        const Expression& Left() const { return *left; }
        const Expression& Right() const { return *right; }

        static bool classof(const Node* node) { return node->GetKind() == Kind::Binary; }
    };

    class Symbol final : public Expression {
        const std::string name;

    public:
        Symbol(const Token& identifier)
            : Expression(Kind::Symbol, identifier.span), name(identifier.GetValue<std::string>(Token::Identifier)) {}
        void Accept(Visitor& visitor) const override { visitor.Visit(*this); }

        const std::string& Name() const { return name; }

        static bool classof(const Node* node) { return node->GetKind() == Kind::Symbol; }
    };

    class Declaration final : public Statement {
        const SourceSpan keyword;
        const Spanned<std::string> identifier;
        const Spanned<std::string> type;
        const bool constant;
        const std::unique_ptr<Expression> initializer;

    public:
        Declaration(const Token& keyword, const Token& identifier, const Token& type, std::unique_ptr<Expression> initializer, SourceSpan semiColon)
            : Statement(Kind::Declaration, SourceSpan::FromTo(keyword.span, semiColon)),
              keyword(keyword.span),
              identifier(identifier.GetValue<std::string>(Token::Identifier), identifier.span),
              type(type.GetValue<std::string>(Token::Identifier), type.span),
              constant(keyword.Matches(Token::KwConst)),
              initializer(std::move(initializer)) {
            assert(keyword.Matches(Token::KwLet, Token::KwConst) && "Expected let or const");
            assert((!constant || this->initializer) && "Constant declarations must have an initializer");
        }
        void Accept(Visitor& visitor) const override { visitor.Visit(*this); }

        const SourceSpan& KeywordSpan() const { return keyword; }
        const Spanned<std::string>& Identifier() const { return identifier; }
        const Spanned<std::string>& Type() const { return type; }
        bool Constant() const { return constant; }
        const Expression* Initializer() const { return initializer.get(); }

        static bool classof(const Node* node) { return node->GetKind() == Kind::Declaration; }
    };

    class Assignment final : public Statement {
        const Spanned<std::string> identifier;
        const std::unique_ptr<Expression> operand;

    public:
        explicit Assignment(const Token& identifier, std::unique_ptr<Expression> operand, SourceSpan semiColon)
            : Statement(Kind::Assignment, SourceSpan::FromTo(identifier.span, semiColon)),
              identifier(identifier.GetValue<std::string>(Token::Identifier), identifier.span),
              operand(std::move(operand)) {
            Require(this->operand);
        }
        void Accept(Visitor& visitor) const override { visitor.Visit(*this); }

        const Spanned<std::string>& Identifier() const { return identifier; }
        const Expression& Operand() const { return *operand; }

        static bool classof(const Node* node) { return node->GetKind() == Kind::Assignment; }
    };

    class ExpressionStatement final : public Statement {
        const std::unique_ptr<Expression> expression;

    public:
        ExpressionStatement(std::unique_ptr<Expression> expression, SourceSpan semiColon)
            : Statement(Kind::ExpressionStatement, SourceSpan::FromTo(Require(expression).Span(), semiColon)),
              expression(std::move(expression)) {
        }
        void Accept(Visitor& visitor) const override { visitor.Visit(*this); }

        const Expression& Value() const { return *expression; }

        static bool classof(const Node* node) { return node->GetKind() == Kind::ExpressionStatement; }
    };

    class Program final : public Node {
        const std::vector<std::unique_ptr<Statement>> statements;

        static SourceSpan StatementsSpan(const std::vector<std::unique_ptr<Statement>>& statements) {
            assert(!statements.empty() && "Programs must have at least one statement");
            for (const auto& statement : statements)
                Require(statement);
            return SourceSpan::FromTo(statements.front()->Span(), statements.back()->Span());
        }

    public:
        Program(std::vector<std::unique_ptr<Statement>> statements)
            : Node(Kind::Program, StatementsSpan(statements)), statements(std::move(statements)) {}
        void Accept(Visitor& visitor) const override { visitor.Visit(*this); }

        auto Statements() const {
            return statements | std::views::transform([](const auto& statement) -> const Statement& { return *statement; });
        }

        static bool classof(const Node* node) { return node->GetKind() == Kind::Program; }
    };
}  // namespace ast
