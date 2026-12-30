#include "token.hpp"

#include <gtest/gtest.h>

namespace {
    TEST(TokenTest, MatchesSingleTypes) {
        const auto integer = Token::FromInteger(42, {});
        EXPECT_TRUE(integer.Matches(Token::Integer));
        EXPECT_FALSE(integer.Matches(Token::Float));
        EXPECT_FALSE(integer.NotMatches(Token::Integer));
        EXPECT_TRUE(integer.NotMatches(Token::Float));

        const auto equals = Token::FromType('=', {});
        EXPECT_TRUE(equals.Matches('='));
        EXPECT_FALSE(equals.Matches('+'));
    }

    TEST(TokenTest, MatchesAnyOfMultipleTypes) {
        const auto keyword = Token::FromType(Token::KwLet, {});
        EXPECT_TRUE(keyword.Matches(Token::KwLet, Token::KwConst));
        EXPECT_TRUE(keyword.Matches(Token::KwConst, Token::KwLet));
        EXPECT_FALSE(keyword.Matches(Token::Integer, Token::Float));

        const auto plus = Token::FromType('+', {});
        EXPECT_TRUE(plus.Matches('+', '-'));
        EXPECT_TRUE(plus.Matches(Token::Integer, '+'));
        EXPECT_FALSE(plus.Matches('*', '/', '%'));
    }

    TEST(TokenTest, NotMatchesMeansNoneOfTheTypesMatch) {
        const auto keyword = Token::FromType(Token::KwLet, {});
        EXPECT_FALSE(keyword.NotMatches(Token::KwLet, Token::KwConst));
        EXPECT_FALSE(keyword.NotMatches(Token::KwConst, Token::KwLet));
        EXPECT_TRUE(keyword.NotMatches(Token::Integer, Token::Float));

        const auto plus = Token::FromType('+', {});
        EXPECT_FALSE(plus.NotMatches('+', '-'));
        EXPECT_FALSE(plus.NotMatches(Token::Integer, '+'));
        EXPECT_TRUE(plus.NotMatches('*', '/', '%'));
    }
}  // namespace
