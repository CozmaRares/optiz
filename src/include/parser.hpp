#pragma once

#include <array>
#include <cstddef>
#include <expected>
#include <memory>

#include "ast.hpp"
#include "lexer.hpp"

struct ParseError final : Error {
    using Error::Error;

    void Print() const override {
        PrintDiagnostic("Parse error: {}", message);
    }
};

template <typename T>
using ParseResult = std::expected<std::unique_ptr<T>, std::unique_ptr<Error>>;

class Parser {
    // LL(K): the current token plus K - 1 future tokens.
    static constexpr size_t K = 2;
    static_assert(K >= 2, "Statement parsing requires at least LL(2) lookahead");

    Lexer& lexer;
    std::array<Token, K> tokens{};
    size_t current = 0;

    const Token& CurrentToken() const { return tokens[current]; }
    template <size_t Offset = 1>
    const Token& NextToken() const {
        static_assert(Offset > 0 && Offset < K, "Lookahead offset must be between 1 and K - 1");
        return tokens[(current + Offset) % K];
    }

    std::expected<void, std::unique_ptr<LexError>> Advance();

    ParseResult<ast::Statement> Statement();
    ParseResult<ast::Declaration> Declaration();
    ParseResult<ast::Assignment> Assignment();
    ParseResult<ast::Symbol> Symbol();
    ParseResult<ast::Expression> Expression();
    ParseResult<ast::Expression> Term();
    ParseResult<ast::Expression> Factor();

    template <typename... Args>
    std::unexpected<std::unique_ptr<Error>> Fail(std::format_string<Args...> format, Args&&... args) {
        return std::unexpected<std::unique_ptr<Error>>(std::make_unique<ParseError>(CurrentToken().span, format, std::forward<Args>(args)...));
    }

public:
    explicit Parser(Lexer& lexer) : lexer(lexer) {}

    ParseResult<ast::Program> Parse();
};
