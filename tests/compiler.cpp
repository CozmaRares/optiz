#include <gtest/gtest.h>
#include <llvm/ADT/SmallString.h>
#include <llvm/Support/FileSystem.h>
#include <llvm/Support/Path.h>
#include <llvm/Support/Program.h>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>

#include "resources.hpp"

namespace {
    std::string ReadFile(const std::string& path) {
        std::ifstream input(path, std::ios::binary);
        return { std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>() };
    }

    std::string Lowercase(std::string text) {
        std::ranges::transform(text, text.begin(), [](unsigned char ch) { return std::tolower(ch); });
        return text;
    }

    class CompilerTest : public testing::Test {
    protected:
        llvm::SmallString<128> directory;
        std::string compiler;
        std::string outputPath;
        std::string diagnosticsPath;
        std::string diagnostics;
        std::string processError;
        int compileStatus    = -1;
        bool executionFailed = false;

        void SetUp() override {
            ASSERT_FALSE(llvm::sys::fs::createUniqueDirectory("optiz-tests", directory));
            llvm::SmallString<128> compilerPath("build/optiz");
            ASSERT_FALSE(llvm::sys::fs::make_absolute(compilerPath));
            compiler        = compilerPath.str().str();
            outputPath      = (llvm::Twine(directory) + "/output").str();
            diagnosticsPath = (llvm::Twine(directory) + "/stderr").str();
        }

        void TearDown() override {
            if (!directory.empty())
                EXPECT_FALSE(llvm::sys::fs::remove_directories(directory));
        }

        void Compile(std::string_view resource, bool ir = false) {
            const auto inputPath = test::ResourcePath(resource);
            ASSERT_TRUE(llvm::sys::fs::exists(inputPath)) << "Missing test resource: " << inputPath;
            llvm::SmallVector<llvm::StringRef, 8> args{ compiler };
            if (ir)
                args.push_back("ir");
            args.append({ inputPath, "-o", outputPath });
            const std::optional<llvm::StringRef> redirects[] = { std::nullopt, std::nullopt, diagnosticsPath };
            compileStatus                                    = llvm::sys::ExecuteAndWait(compiler, args, std::nullopt, redirects, 15, 0, &processError, &executionFailed);
            ASSERT_FALSE(executionFailed) << processError;
            diagnostics = ReadFile(diagnosticsPath);
        }
    };

    struct ExecutionCase {
        const char* name;
        const char* resource;
        int expected;
    };

    class ExecutionTest : public CompilerTest, public testing::WithParamInterface<ExecutionCase> {};

    TEST_P(ExecutionTest, CompilesAndReturnsExpectedExitValue) {
        const auto& test = GetParam();
        ASSERT_NO_FATAL_FAILURE(Compile(test.resource));
        ASSERT_EQ(compileStatus, 0) << diagnostics << processError;
        const int status = llvm::sys::ExecuteAndWait(outputPath, { outputPath }, std::nullopt, {}, 15, 0, &processError, &executionFailed);
        ASSERT_FALSE(executionFailed) << processError;
        EXPECT_EQ(status, test.expected) << processError;
    }

    const ExecutionCase executionCases[] = {
        { "Arithmetic", "arithmetic.optiz", 14 },
        { "Assignment", "assignment.optiz", 12 },
        { "TypedZeroInitialization", "typed_zero_initialization.optiz", 0 },
        { "FloatingWidthAssignments", "floating_width_assignments.optiz", 2 },
        { "MixedFloatingTypes", "mixed_floating_types.optiz", 10 },
        { "Unsigned32Division", "unsigned32_division.optiz", 255 },
        { "Unsigned64Division", "unsigned64_division.optiz", 255 },
        { "SignedDivision", "signed_division.optiz", 6 },
        { "Signed64Limits", "signed64_limits.optiz", 9 },
        { "IntegerNarrowing", "integer_narrowing.optiz", 7 },
        { "UnsignedIntegerWidening", "unsigned_integer_widening.optiz", 5 },
        { "Float32Precision", "float32_precision.optiz", 0 },
        { "DeclarationOnly", "declaration_only.optiz", 0 },
        { "AssignIsAnIdentifier", "assign_is_an_identifier.optiz", 8 },
        { "BareSymbolExpression", "bare_symbol_expression.optiz", 4 },
        { "ParenthesizedSymbolExpression", "parenthesized_symbol_expression.optiz", 4 },
        { "SymbolExpression", "symbol_expression.optiz", 7 },
        { "KeywordPrefixIdentifier", "keyword_prefix_identifier.optiz", 7 },
        { "RepeatedAssignments", "repeated_assignments.optiz", 6 },
        { "FinalAssignment", "final_assignment.optiz", 5 },
    };

    INSTANTIATE_TEST_SUITE_P(Programs, ExecutionTest, testing::ValuesIn(executionCases),
                             [](const testing::TestParamInfo<ExecutionCase>& info) { return info.param.name; });

    struct DiagnosticCase {
        const char* name;
        const char* resource;
        const char* message;
        const char* position;
    };

    class DiagnosticTest : public CompilerTest, public testing::WithParamInterface<DiagnosticCase> {};

    TEST_P(DiagnosticTest, ReportsErrorAtExpectedPosition) {
        const auto& test = GetParam();
        ASSERT_NO_FATAL_FAILURE(Compile(test.resource, true));
        EXPECT_GT(compileStatus, 0) << processError;
        EXPECT_NE(Lowercase(diagnostics).find(test.message), std::string::npos) << diagnostics;
        EXPECT_NE(diagnostics.find(test.position), std::string::npos) << diagnostics;
    }

    const DiagnosticCase diagnosticCases[] = {
        { "UnknownVariable", "unknown_variable.optiz", "unknown variable 'missing'", "1:16:" },
        { "SelfReference", "self_reference.optiz", "unknown variable 'x'", "1:16:" },
        { "AssignmentBeforeDeclaration", "assignment_before_declaration.optiz", "unknown variable 'x'", "1:1:" },
        { "DuplicateDeclaration", "duplicate_declaration.optiz", "already declared", "1:19:" },
        { "MissingConstInitializer", "missing_const_initializer.optiz", "const requires an initializer", "1:15:" },
        { "ConstAssignment", "const_assignment.optiz", "cannot assign to const", "1:21:" },
        { "UnknownType", "unknown_type.optiz", "unknown type 'point'", "1:12:" },
        { "MissingColon", "missing_colon.optiz", "expected ':'", "1:7:" },
        { "MissingDeclarationSemicolon", "missing_declaration_semicolon.optiz", "expected ';'", "1:17:" },
        { "MissingAssignmentSemicolon", "missing_assignment_semicolon.optiz", "expected ';'", "1:20:" },
        { "MissingExpressionSemicolon", "missing_expression_semicolon.optiz", "expected ';' after expression", "1:2:" },
        { "InvalidAssignmentTarget", "invalid_assignment_target.optiz", "expected ';' after expression", "1:7:" },
        { "IntegerOverflow", "integer_overflow.optiz", "integer literal out of range", "1:17:" },
        { "MissingAssignmentTarget", "missing_assignment_target.optiz", "expected a variable", "1:1:" },
        { "InvalidSymbolExpression", "invalid_symbol_expression.optiz", "expected ';' after expression", "1:3:" },
        { "MissingAssignmentValue", "missing_assignment_value.optiz", "expected a variable", "1:5:" },
        { "AssignmentIsNotAnExpression", "assignment_is_not_an_expression.optiz", "expected ')'", "1:18:" },
        { "ParenthesizedAssignmentTarget", "parenthesized_assignment_target.optiz", "expected ';' after expression", "1:19:" },
        { "CompoundAssignmentTarget", "compound_assignment_target.optiz", "expected ';' after expression", "1:21:" },
        { "LookaheadLexError", "lookahead_lex_error.optiz", "unknown character", "1:17:" },
        { "EmptyInput", "empty_input.optiz", "expected an expression or declaration", "1:1:" },
        { "FloatToSignedInteger", "float_to_signed_integer.optiz", "cannot assign 'double' to 'int32'", "1:16:" },
        { "UnsignedIntegerToDouble", "unsigned_integer_to_double.optiz", "cannot assign 'uint32' to 'double'", "2:17:" },
        { "DoubleToUnsignedInteger", "double_to_unsigned_integer.optiz", "cannot assign 'double' to 'uint32'", "2:17:" },
        { "IntegerToFloat", "integer_to_float.optiz", "cannot assign 'int64' to 'float'", "1:16:" },
        { "ConstIntegerToDouble", "const_integer_to_double.optiz", "cannot assign 'int64' to 'double'", "1:19:" },
        { "IntegerToFloatAssignment", "integer_to_float_assignment.optiz", "cannot assign 'uint64' to 'double'", "3:5:" },
        { "FloatToIntegerAssignment", "float_to_integer_assignment.optiz", "cannot assign 'float' to 'int32'", "3:5:" },
        { "MixedIntegerFloatArithmetic", "mixed_integer_float_arithmetic.optiz", "cannot mix 'int64' and 'double' in arithmetic", "1:3:" },
        { "MixedFloatIntegerArithmetic", "mixed_float_integer_arithmetic.optiz", "cannot mix 'double' and 'int64' in arithmetic", "1:5:" },
    };

    INSTANTIATE_TEST_SUITE_P(Errors, DiagnosticTest, testing::ValuesIn(diagnosticCases),
                             [](const testing::TestParamInfo<DiagnosticCase>& info) { return info.param.name; });

    TEST_F(CompilerTest, EmitsStorageForAllSixNumericTypes) {
        ASSERT_NO_FATAL_FAILURE(Compile("numeric_storage.optiz", true));
        ASSERT_EQ(compileStatus, 0) << diagnostics << processError;
        const auto ir = ReadFile(outputPath);
        for (const auto* storage : { "%a = alloca i32", "%b = alloca i64", "%c = alloca i32", "%d = alloca i64", "%e = alloca float", "%f = alloca double" }) {
            EXPECT_NE(ir.find(storage), std::string::npos) << "Missing storage: " << storage << '\n'
                                                           << ir;
        }
    }
}  // namespace
