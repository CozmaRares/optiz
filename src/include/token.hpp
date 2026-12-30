#pragma once

#include <cassert>
#include <cstdint>
#include <string>
#include <string_view>
#include <variant>

#include "source.hpp"

struct Token {
    enum Type {
        End     = 0,
        Integer = 256,
        Float,
        Identifier,
        KwLet,
        KwConst,
    };

    using Value = std::variant<std::monostate, uint64_t, double, std::string>;

    int type = End;
    Value value{};
    SourceSpan span;

    template <typename T>
    const T& GetValue(Type expectedType) const {
        assert(Matches(expectedType) && "Unexpected token type for value access");
        return std::get<T>(value);
    }

    static Token FromType(int type, SourceSpan span) {
        Token t;
        t.type = type;
        t.span = span;
        return t;
    }

    static Token FromInteger(uint64_t integerValue, SourceSpan span) {
        Token t;
        t.type  = Integer;
        t.value = integerValue;
        t.span  = span;
        return t;
    }

    static Token FromFloat(double floatValue, SourceSpan span) {
        Token t;
        t.type  = Float;
        t.value = floatValue;
        t.span  = span;
        return t;
    }

    static Token FromString(int type, std::string_view stringValue, SourceSpan span) {
        Token t;
        t.type  = type;
        t.value = std::string(stringValue);
        t.span  = span;
        return t;
    }

    inline bool Matches(int type2) const {
        return this->type == type2;
    }

    inline bool NotMatches(int type2) const {
        return !Matches(type2);
    }

    template <typename... Ts>
    inline constexpr bool Matches(Ts... types) const {
        return ((type == types) || ...);
    }

    template <typename... Ts>
    inline constexpr bool NotMatches(Ts... types) const {
        return !Matches(types...);
    }

    Token() = default;
};
