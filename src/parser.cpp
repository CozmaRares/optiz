#include "parser.hpp"

#include <memory>

#include "ast.hpp"

#define TRY_ADVANCE()                     \
    if (auto result = Advance(); !result) \
    return std::unexpected(std::move(result.error()))

#define TRY_PARSE(var, expression) \
    auto var = (expression);       \
    if (!var)                      \
    return std::unexpected(std::move(var.error()))

// PROGRAM ::= STATEMENT+ EOF
ParseResult<ast::Program> Parser::Parse() {
    // Prime the complete token window; K advances return the ring to its start.
    for (size_t i = 0; i < K; ++i) {
        TRY_ADVANCE();
    }
    if (CurrentToken().Matches(Token::End))
        return Fail("Expected an expression or declaration");

    std::vector<std::unique_ptr<ast::Statement>> statements;
    while (CurrentToken().NotMatches(Token::End)) {
        TRY_PARSE(statement, Statement());
        statements.push_back(std::move(*statement));
    }
    return std::make_unique<ast::Program>(std::move(statements));
}

// STATEMENT ::= DECLARATION
//             | ASSIGNMENT
//             | E ';'
ParseResult<ast::Statement> Parser::Statement() {
    if (CurrentToken().Matches(Token::KwLet, Token::KwConst)) {
        TRY_PARSE(declaration, Declaration());
        return declaration;
    }

    if (CurrentToken().Matches(Token::Identifier) && NextToken<1>().Matches('=')) {
        TRY_PARSE(assignment, Assignment());
        return assignment;
    }

    TRY_PARSE(expression, Expression());

    if (CurrentToken().NotMatches(';'))
        return Fail("Expected ';' after expression");
    const auto semiColon = CurrentToken().span;
    TRY_ADVANCE();
    return std::make_unique<ast::ExpressionStatement>(std::move(*expression), semiColon);
}

// ASSIGNMENT ::= IDENT '=' E ';'
ParseResult<ast::Assignment> Parser::Assignment() {
    if (CurrentToken().NotMatches(Token::Identifier))
        return Fail("Expected an assignment target");
    const auto identifier = CurrentToken();
    TRY_ADVANCE();

    if (CurrentToken().NotMatches('='))
        return Fail("Expected '=' after assignment target");
    TRY_ADVANCE();

    TRY_PARSE(operand, Expression());

    if (CurrentToken().NotMatches(';'))
        return Fail("Expected ';' after assignment");
    const auto semiColon = CurrentToken().span;
    TRY_ADVANCE();
    return std::make_unique<ast::Assignment>(identifier, std::move(*operand), semiColon);
}

// SYMBOL ::= IDENT
ParseResult<ast::Symbol> Parser::Symbol() {
    if (CurrentToken().NotMatches(Token::Identifier))
        return Fail("Expected a symbol");
    auto symbol = std::make_unique<ast::Symbol>(CurrentToken());
    TRY_ADVANCE();
    return symbol;
}

// DECLARATION ::= 'let' IDENT ':' IDENT ('=' E)? ';'
//               | 'const' IDENT ':' IDENT '=' E ';'
ParseResult<ast::Declaration> Parser::Declaration() {
    const auto keyword = CurrentToken();
    TRY_ADVANCE();

    if (CurrentToken().NotMatches(Token::Identifier))
        return Fail("Expected a variable name");
    const auto identifier = CurrentToken();
    TRY_ADVANCE();

    if (CurrentToken().NotMatches(':'))
        return Fail("Expected ':' after variable name");
    TRY_ADVANCE();

    if (CurrentToken().NotMatches(Token::Identifier))
        return Fail("Expected a type name");
    const auto type = CurrentToken();
    TRY_ADVANCE();

    std::unique_ptr<ast::Expression> initializer;
    if (CurrentToken().Matches('=')) {
        TRY_ADVANCE();
        TRY_PARSE(expression, Expression());
        initializer = std::move(*expression);
    } else if (keyword.Matches(Token::KwConst)) {
        return Fail("const requires an initializer");
    }

    if (CurrentToken().NotMatches(';'))
        return Fail("Expected ';' after declaration");
    const auto semiColon = CurrentToken().span;
    TRY_ADVANCE();
    return std::make_unique<ast::Declaration>(keyword, identifier, type, std::move(initializer), semiColon);
}

// E ::= T (('+' | '-') E)?
ParseResult<ast::Expression> Parser::Expression() {
    TRY_PARSE(left, Term());

    const auto op = CurrentToken();
    if (op.NotMatches('+', '-'))
        return left;
    TRY_ADVANCE();

    TRY_PARSE(right, Expression());

    return std::make_unique<ast::Binary>(op, std::move(*left), std::move(*right));
}

// T ::= F (('*' | '/' | '%') T)?
ParseResult<ast::Expression> Parser::Term() {
    TRY_PARSE(left, Factor());

    const auto op = CurrentToken();
    if (op.NotMatches('*', '/', '%'))
        return left;
    TRY_ADVANCE();

    TRY_PARSE(right, Term());

    return std::make_unique<ast::Binary>(op, std::move(*left), std::move(*right));
}

// F ::= ('+' | '-') F | INT | FLOAT | SYMBOL | '(' E ')'
ParseResult<ast::Expression> Parser::Factor() {
    switch (CurrentToken().type) {
        case '+':
        case '-': {
            const auto op = CurrentToken();
            TRY_ADVANCE();

            TRY_PARSE(factor, Factor());

            return std::make_unique<ast::Unary>(op, std::move(*factor));
        }
        case Token::Identifier: {
            TRY_PARSE(symbol, Symbol());
            return symbol;
        }
        case Token::Integer: {
            auto expression = std::make_unique<ast::Integer>(CurrentToken());
            TRY_ADVANCE();

            return expression;
        }
        case Token::Float: {
            auto expression = std::make_unique<ast::Float>(CurrentToken());
            TRY_ADVANCE();

            return expression;
        }
        case '(': {
            TRY_ADVANCE();

            TRY_PARSE(expression, Expression());

            if (CurrentToken().NotMatches(')'))
                return Fail("Expected '{}'", ')');
            TRY_ADVANCE();

            return expression;
        }
        default:
            return Fail("Expected a variable, integer, float, or '('");
    }
}

std::expected<void, std::unique_ptr<LexError>> Parser::Advance() {
    auto result = lexer.NextToken();
    if (!result)
        return std::unexpected(std::make_unique<LexError>(std::move(result.error())));
    tokens[current] = std::move(*result);
    current         = (current + 1) % K;
    return {};
}
