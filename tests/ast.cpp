#include <gtest/gtest.h>
#include <llvm/Support/Casting.h>

#include <ranges>
#include <sstream>
#include <string_view>
#include <type_traits>

#include "ast_printer.hpp"
#include "parser.hpp"
#include "resources.hpp"

namespace {
    ParseResult<ast::Program> Parse(const std::string& source) {
        std::istringstream input(source);
        Lexer lexer(&input);
        Parser parser(lexer);
        return parser.Parse();
    }

    class AstTest : public testing::Test {
    protected:
        std::string source;
        std::unique_ptr<ast::Program> program;

        void SetUp() override {
            auto resource = test::ReadResource("ast_statements.optiz");
            ASSERT_TRUE(resource) << resource.error();
            source      = std::move(*resource);
            auto parsed = Parse(source);
            ASSERT_TRUE(parsed) << parsed.error()->message;
            program = std::move(*parsed);
        }
    };

    TEST_F(AstTest, OwnsStatementsAndPreservesHierarchy) {
        auto statements = program->Statements();
        static_assert(std::is_same_v<std::ranges::range_reference_t<decltype(statements)>, const ast::Statement&>);
        EXPECT_EQ(std::ranges::distance(statements), 4);
        EXPECT_EQ(program->Span().offset, 0);
        EXPECT_EQ(program->Span().End(), source.size());
        EXPECT_FALSE(llvm::isa<ast::Expression>(program.get()));
        EXPECT_FALSE(llvm::isa<ast::Statement>(program.get()));

        const auto& declaration = *statements.begin();
        EXPECT_TRUE(llvm::isa<ast::Statement>(&declaration));
        EXPECT_FALSE(llvm::isa<ast::Expression>(&declaration));
        EXPECT_EQ(llvm::dyn_cast<ast::Symbol>(&declaration), nullptr);
    }

    TEST_F(AstTest, RetainsDeclarationNamesSpansAndOptionalInitializers) {
        auto statements         = program->Statements();
        auto it                 = statements.begin();
        const auto& declaration = llvm::cast<ast::Declaration>(*it++);
        EXPECT_EQ(declaration.Identifier().value, "count");
        EXPECT_EQ(declaration.Type().value, "int32");
        EXPECT_FALSE(declaration.Constant());
        EXPECT_EQ(declaration.Initializer(), nullptr);
        EXPECT_EQ(declaration.Type().span.offset, source.find("int32"));
        EXPECT_EQ(declaration.Identifier().span.offset, source.find("count"));
        EXPECT_EQ(declaration.KeywordSpan().length, 3);
        EXPECT_EQ(declaration.Span().End(), source.find(';') + 1);

        const auto& constant = llvm::cast<ast::Declaration>(*it);
        EXPECT_TRUE(constant.Constant());
        ASSERT_NE(constant.Initializer(), nullptr);
        ASSERT_TRUE(llvm::isa<ast::Float>(constant.Initializer()));
        EXPECT_DOUBLE_EQ(llvm::cast<ast::Float>(constant.Initializer())->Value(), 2.5);
    }

    TEST_F(AstTest, RetainsAssignmentOperandsAndOperatorSpans) {
        auto statements        = program->Statements();
        auto it                = statements.begin() + 2;
        const auto& assignment = llvm::cast<ast::Assignment>(*it++);
        EXPECT_EQ(assignment.Identifier().value, "count");
        EXPECT_EQ(assignment.Span().offset, source.find("count ="));
        EXPECT_EQ(assignment.Identifier().span.offset, source.find("count ="));
        const auto& binary = llvm::cast<ast::Binary>(assignment.Operand());
        EXPECT_EQ(binary.Operator().span.offset, source.find('+'));
        const auto& unary = llvm::cast<ast::Unary>(binary.Left());
        EXPECT_EQ(unary.Operator().span.offset, source.find('-'));
        EXPECT_EQ(llvm::cast<ast::Integer>(unary.Operand()).Value(), 3);
        const auto& last = llvm::cast<ast::ExpressionStatement>(*it);
        EXPECT_EQ(llvm::cast<ast::Symbol>(last.Value()).Name(), "count");
    }

    TEST_F(AstTest, PrintsAProgramThatCanBeParsedAgain) {
        std::ostringstream printed;
        AstPrinter printer(printed);
        printer.Print(*program);
        auto expected = test::ReadResource("ast_statements_printed.optiz");
        ASSERT_TRUE(expected) << expected.error();
        EXPECT_EQ(printed.str(), *expected);
        auto parsed = Parse(printed.str());
        ASSERT_TRUE(parsed) << parsed.error()->message;
        EXPECT_EQ(std::ranges::distance((*parsed)->Statements()), 4);
    }

    TEST(ParserTest, AcceptsUnresolvedTypeNames) {
        auto resource = test::ReadResource("unresolved_type.optiz");
        ASSERT_TRUE(resource) << resource.error();
        auto parsed = Parse(*resource);
        ASSERT_TRUE(parsed) << parsed.error()->message;
        const auto& declaration = llvm::cast<ast::Declaration>(*(*parsed)->Statements().begin());
        EXPECT_EQ(declaration.Type().value, "Point");
    }

    TEST(ParserTest, OwnsIdentifierTextAcrossLexerRefills) {
        const std::string longName(20000, 'x');
        auto resource = test::ReadResource("long_identifier.optiz");
        ASSERT_TRUE(resource) << resource.error();
        auto parsed = Parse(*resource);
        ASSERT_TRUE(parsed) << parsed.error()->message;
        auto statements = (*parsed)->Statements();
        EXPECT_EQ(llvm::cast<ast::Declaration>(*statements.begin()).Identifier().value, longName);
        const auto& reference = llvm::cast<ast::ExpressionStatement>(*(statements.begin() + 1));
        EXPECT_EQ(llvm::cast<ast::Symbol>(reference.Value()).Name(), longName);
    }

#ifndef NDEBUG
    SourceSpan Span(size_t offset, size_t length = 1) { return { offset, length, { 1, offset + 1 } }; }

    std::unique_ptr<ast::Expression> Integer(size_t offset = 2) {
        return std::make_unique<ast::Integer>(Token::FromInteger(1, Span(offset)));
    }

    void InvalidConstruction(std::string_view mode) {
        const auto op = Token::FromType('+', Span(0));
        if (mode == "UnaryNull")
            ast::Unary node(op, nullptr);
        else if (mode == "BinaryLeftNull")
            ast::Binary node(op, nullptr, Integer());
        else if (mode == "BinaryRightNull")
            ast::Binary node(op, Integer(), nullptr);
        else if (mode == "AssignmentNull")
            ast::Assignment node(Token::FromString(Token::Identifier, "x", Span(7)), nullptr, Span(11));
        else if (mode == "ExpressionNull")
            ast::ExpressionStatement node(nullptr, Span(4));
        else if (mode == "ProgramEmpty")
            ast::Program node({});
        else if (mode == "ProgramNull") {
            std::vector<std::unique_ptr<ast::Statement>> statements;
            statements.push_back(nullptr);
            ast::Program node(std::move(statements));
        } else if (mode == "ConstNoInitializer") {
            ast::Declaration node(Token::FromType(Token::KwConst, Span(0, 5)),
                                  Token::FromString(Token::Identifier, "x", Span(6)),
                                  Token::FromString(Token::Identifier, "int32", Span(9, 5)), nullptr, Span(14));
        } else if (mode == "IntegerWrongToken")
            ast::Integer node(Token::FromFloat(1.0, Span(0)));
        else if (mode == "FloatWrongToken")
            ast::Float node(Token::FromInteger(1, Span(0)));
        else if (mode == "SymbolWrongToken")
            ast::Symbol node(Token::FromInteger(1, Span(0)));
        else if (mode == "UnaryWrongOperator")
            ast::Unary node(Token::FromType('*', Span(0)), Integer());
        else if (mode == "BinaryWrongOperator")
            ast::Binary node(Token::FromType('=', Span(2)), Integer(0), Integer(4));
        else if (mode == "DeclarationWrongKeyword") {
            ast::Declaration node(Token::FromType('+', Span(0)),
                                  Token::FromString(Token::Identifier, "x", Span(6)),
                                  Token::FromString(Token::Identifier, "int32", Span(9, 5)), nullptr, Span(14));
        } else
            FAIL() << "Unknown construction case: " << mode;
    }

    class AstDeathTest : public testing::TestWithParam<const char*> {};

    TEST_P(AstDeathTest, RejectsInvalidConstruction) {
        EXPECT_DEATH(InvalidConstruction(GetParam()), "Assertion");
    }

    INSTANTIATE_TEST_SUITE_P(Constructors, AstDeathTest,
                             testing::Values("UnaryNull", "BinaryLeftNull", "BinaryRightNull", "AssignmentNull",
                                             "ExpressionNull", "ProgramEmpty", "ProgramNull", "ConstNoInitializer",
                                             "IntegerWrongToken", "FloatWrongToken", "SymbolWrongToken",
                                             "UnaryWrongOperator", "BinaryWrongOperator", "DeclarationWrongKeyword"),
                             [](const testing::TestParamInfo<const char*>& info) { return info.param; });
#endif
}  // namespace
