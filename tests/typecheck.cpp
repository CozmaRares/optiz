#include "typecheck.hpp"

#include <gtest/gtest.h>
#include <llvm/Support/Casting.h>

#include <sstream>

#include "parser.hpp"
#include "resources.hpp"

namespace {
    using types::NumericType;

    class TypecheckTest : public testing::Test {
    protected:
        std::unique_ptr<ast::Program> program;

        void ParseResource(const char* name) {
            auto source = test::ReadResource(name);
            ASSERT_TRUE(source) << source.error();
            std::istringstream input(*source);
            Lexer lexer(&input);
            Parser parser(lexer);
            auto parsed = parser.Parse();
            ASSERT_TRUE(parsed) << parsed.error()->message;
            program = std::move(*parsed);
        }
    };

    TEST_F(TypecheckTest, ResolvesReadsAndWritesToTheSameDeclaration) {
        ASSERT_NO_FATAL_FAILURE(ParseResource("assignment.optiz"));
        auto checked = TypecheckVisitor::Check(*program);
        ASSERT_TRUE(checked) << checked.error()->message;
        auto statements        = program->Statements();
        auto it                = statements.begin();
        const auto& x          = llvm::cast<ast::Declaration>(*it++);
        const auto& y          = llvm::cast<ast::Declaration>(*it++);
        const auto& assignment = llvm::cast<ast::Assignment>(*it++);
        const auto& sum        = llvm::cast<ast::Binary>(assignment.Operand());
        const auto& result     = llvm::cast<ast::Symbol>(llvm::cast<ast::ExpressionStatement>(*it).Value());

        EXPECT_EQ(&checked->Program(), program.get());
        EXPECT_EQ(checked->DeclaredTypeOf(x), NumericType::Int32);
        EXPECT_EQ(checked->DeclaredTypeOf(y), NumericType::Int64);
        EXPECT_EQ(&checked->DeclarationOf(sum.Left()), &x);
        EXPECT_EQ(&checked->DeclarationOf(sum.Right()), &y);
        EXPECT_EQ(&checked->DeclarationOf(assignment), &x);
        EXPECT_EQ(&checked->DeclarationOf(result), &x);
        EXPECT_EQ(checked->TypeOf(sum.Left()), NumericType::Int32);
        EXPECT_EQ(checked->TypeOf(sum.Right()), NumericType::Int64);
        EXPECT_EQ(checked->TypeOf(sum), NumericType::Int64);
        EXPECT_EQ(checked->TypeOf(result), NumericType::Int32);
    }

    TEST_F(TypecheckTest, SeparatesDeclaredTypesFromInitializerTypes) {
        ASSERT_NO_FATAL_FAILURE(ParseResource("mixed_floating_types.optiz"));
        auto checked = TypecheckVisitor::Check(*program);
        ASSERT_TRUE(checked) << checked.error()->message;
        auto statements = program->Statements();
        const auto& x   = llvm::cast<ast::Declaration>(*statements.begin());
        const auto& sum = llvm::cast<ast::Binary>(llvm::cast<ast::ExpressionStatement>(*(statements.begin() + 2)).Value());

        EXPECT_EQ(checked->DeclaredTypeOf(x), NumericType::Float);
        ASSERT_NE(x.Initializer(), nullptr);
        EXPECT_EQ(checked->TypeOf(*x.Initializer()), NumericType::Double);
        EXPECT_EQ(checked->TypeOf(sum.Left()), NumericType::Float);
        EXPECT_EQ(checked->TypeOf(sum.Right()), NumericType::Double);
        EXPECT_EQ(checked->TypeOf(sum), NumericType::Double);
    }

    TEST_F(TypecheckTest, InfersUnsignedLiteralAndArithmeticTypes) {
        ASSERT_NO_FATAL_FAILURE(ParseResource("unsigned64_division.optiz"));
        auto checked = TypecheckVisitor::Check(*program);
        ASSERT_TRUE(checked) << checked.error()->message;
        auto statements       = program->Statements();
        const auto& x         = llvm::cast<ast::Declaration>(*statements.begin());
        const auto& remainder = llvm::cast<ast::Binary>(llvm::cast<ast::ExpressionStatement>(*(statements.begin() + 3)).Value());

        ASSERT_NE(x.Initializer(), nullptr);
        EXPECT_EQ(checked->TypeOf(*x.Initializer()), NumericType::Uint64);
        EXPECT_EQ(checked->TypeOf(remainder.Left()), NumericType::Uint64);
        EXPECT_EQ(checked->TypeOf(remainder.Right()), NumericType::Int64);
        EXPECT_EQ(checked->TypeOf(remainder), NumericType::Uint64);
    }

    TEST_F(TypecheckTest, ResolvesAllBuiltinDeclarationTypes) {
        ASSERT_NO_FATAL_FAILURE(ParseResource("numeric_storage.optiz"));
        auto checked = TypecheckVisitor::Check(*program);
        ASSERT_TRUE(checked) << checked.error()->message;
        const NumericType expected[] = { NumericType::Int32, NumericType::Int64, NumericType::Uint32, NumericType::Uint64, NumericType::Float, NumericType::Double };
        auto statements              = program->Statements();
        auto it                      = statements.begin();
        for (auto type : expected) {
            const auto& declaration = llvm::cast<ast::Declaration>(*it++);
            EXPECT_EQ(checked->DeclaredTypeOf(declaration), type);
        }
        EXPECT_EQ(checked->TypeOf(llvm::cast<ast::ExpressionStatement>(*it).Value()), NumericType::Int32);
    }

    TEST_F(TypecheckTest, ChecksHaveIndependentSymbolTables) {
        ASSERT_NO_FATAL_FAILURE(ParseResource("declaration_only.optiz"));
        {
            auto checked = TypecheckVisitor::Check(*program);
            ASSERT_TRUE(checked) << checked.error()->message;
        }
        ASSERT_NO_FATAL_FAILURE(ParseResource("assignment_before_declaration.optiz"));
        auto checked = TypecheckVisitor::Check(*program);
        ASSERT_FALSE(checked);
        EXPECT_EQ(checked.error()->message, "Unknown variable 'x'");
    }

    struct ErrorCase {
        const char* name;
        const char* resource;
        const char* message;
        size_t column;
        size_t line = 1;
    };

    class TypecheckErrorTest : public TypecheckTest, public testing::WithParamInterface<ErrorCase> {};

    TEST_P(TypecheckErrorTest, ReportsSemanticErrorsWithoutCodegen) {
        const auto& test = GetParam();
        ASSERT_NO_FATAL_FAILURE(ParseResource(test.resource));
        auto checked = TypecheckVisitor::Check(*program);
        ASSERT_FALSE(checked);
        ASSERT_NE(checked.error(), nullptr);
        EXPECT_EQ(checked.error()->message, test.message);
        EXPECT_EQ(checked.error()->span.location.line, test.line);
        EXPECT_EQ(checked.error()->span.location.column, test.column);
    }

    const ErrorCase errors[] = {
        { "UnknownVariable", "unknown_variable.optiz", "Unknown variable 'missing'", 16 },
        { "SelfReference", "self_reference.optiz", "Unknown variable 'x'", 16 },
        { "AssignmentBeforeDeclaration", "assignment_before_declaration.optiz", "Unknown variable 'x'", 1 },
        { "DuplicateDeclaration", "duplicate_declaration.optiz", "Variable already declared: 'x'", 19 },
        { "ConstAssignment", "const_assignment.optiz", "Cannot assign to const 'x'", 21 },
        { "UnknownType", "unknown_type.optiz", "Unknown type 'point'", 12 },
        { "UnaryOperand", "typecheck_unary_error.optiz", "Unknown variable 'missing'", 17 },
        { "BinaryLeftOperand", "typecheck_binary_left_error.optiz", "Unknown variable 'left_missing'", 1 },
        { "BinaryRightOperand", "typecheck_binary_right_error.optiz", "Unknown variable 'missing'", 5 },
        { "AssignmentOperand", "typecheck_assignment_rhs_error.optiz", "Unknown variable 'missing'", 19 },
        { "NestedInitializer", "typecheck_nested_initializer_error.optiz", "Unknown variable 'missing'", 26 },
        { "AfterSuccessfulStatement", "typecheck_after_success_error.optiz", "Unknown variable 'missing'", 4 },
        { "FloatToSignedInteger", "float_to_signed_integer.optiz", "Cannot assign 'double' to 'int32'", 16, 1 },
        { "UnsignedIntegerToDouble", "unsigned_integer_to_double.optiz", "Cannot assign 'uint32' to 'double'", 17, 2 },
        { "DoubleToUnsignedInteger", "double_to_unsigned_integer.optiz", "Cannot assign 'double' to 'uint32'", 17, 2 },
        { "IntegerToFloat", "integer_to_float.optiz", "Cannot assign 'int64' to 'float'", 16, 1 },
        { "ConstIntegerToDouble", "const_integer_to_double.optiz", "Cannot assign 'int64' to 'double'", 19, 1 },
        { "IntegerToFloatAssignment", "integer_to_float_assignment.optiz", "Cannot assign 'uint64' to 'double'", 5, 3 },
        { "FloatToIntegerAssignment", "float_to_integer_assignment.optiz", "Cannot assign 'float' to 'int32'", 5, 3 },
        { "MixedIntegerFloatArithmetic", "mixed_integer_float_arithmetic.optiz", "Cannot mix 'int64' and 'double' in arithmetic", 3, 1 },
        { "MixedFloatIntegerArithmetic", "mixed_float_integer_arithmetic.optiz", "Cannot mix 'double' and 'int64' in arithmetic", 5, 1 },
    };

    INSTANTIATE_TEST_SUITE_P(Semantics, TypecheckErrorTest, testing::ValuesIn(errors),
                             [](const testing::TestParamInfo<ErrorCase>& info) { return info.param.name; });
}  // namespace
