#include "codegen.hpp"

#include <llvm/IR/Constants.h>
#include <llvm/IR/Verifier.h>
#include <llvm/Support/raw_ostream.h>

std::expected<llvm::Function*, std::string> CodegenModule::GenerateMain(const TypecheckedProgram& program) {
    if (module.getNamedValue("main"))
        return std::unexpected("Entry point already exists in module: " + module.getModuleIdentifier());

    CodegenVisitor visitor(*this, program);
    llvm::IRBuilderBase::InsertPointGuard insertionPoint(builder);
    auto* type     = llvm::FunctionType::get(builder.getInt32Ty(), false);
    auto* function = llvm::Function::Create(type, llvm::Function::ExternalLinkage, "main", module);
    builder.SetInsertPoint(llvm::BasicBlock::Create(module.getContext(), "entry", function));

    auto* result = visitor.Generate();

    // main returns a process exit value, independent of the expression's type.
    if (result->getType()->isFloatingPointTy()) {
        result = builder.CreateFPToSI(result, builder.getInt32Ty());
    } else {
        result = builder.CreateIntCast(result, builder.getInt32Ty(), true);
    }
    builder.CreateRet(result);

    std::string error;
    llvm::raw_string_ostream diagnostics(error);
    if (llvm::verifyFunction(*function, &diagnostics)) {
        builder.ClearInsertionPoint();
        function->eraseFromParent();
        return std::unexpected("Invalid generated entry point: " + error);
    }
    return function;
}

std::expected<void, std::string> CodegenModule::WriteIR(const std::string& path) const {
    std::string error;
    llvm::raw_string_ostream diagnostics(error);
    if (llvm::verifyModule(module, &diagnostics))
        return std::unexpected("Invalid module: " + error);

    std::error_code fileError;
    llvm::raw_fd_ostream output(path, fileError);
    if (fileError)
        return std::unexpected("Cannot open " + path + ": " + fileError.message());
    module.print(output, nullptr);
    output.close();
    if (output.has_error()) {
        auto message = output.error().message();
        output.clear_error();
        return std::unexpected("Cannot write " + path + ": " + message);
    }
    return {};
}

llvm::Type* CodegenVisitor::Type(types::NumericType type) {
    auto& builder = codegenModule.builder;
    switch (type) {
        case types::NumericType::Int32:
        case types::NumericType::Uint32:
            return builder.getInt32Ty();
        case types::NumericType::Int64:
        case types::NumericType::Uint64:
            return builder.getInt64Ty();
        case types::NumericType::Float:
            return builder.getFloatTy();
        case types::NumericType::Double:
            return builder.getDoubleTy();
    }
    __builtin_unreachable();
}

llvm::Value* CodegenVisitor::Convert(llvm::Value* source, types::NumericType sourceType, types::NumericType target) {
    auto& builder = codegenModule.builder;
    auto* type    = Type(target);
    if (sourceType == target)
        return source;
    if (types::Floating(sourceType) && types::Floating(target))
        return builder.CreateFPCast(source, type);
    if (types::Floating(sourceType))
        return types::Unsigned(target) ? builder.CreateFPToUI(source, type) : builder.CreateFPToSI(source, type);
    if (types::Floating(target))
        return types::Unsigned(sourceType) ? builder.CreateUIToFP(source, type) : builder.CreateSIToFP(source, type);
    return builder.CreateIntCast(source, type, !types::Unsigned(sourceType));
}

llvm::Value* CodegenVisitor::Generate() {
    return Emit(checked.Program());
}

llvm::Value* CodegenVisitor::Emit(const ast::Node& node) {
    node.Accept(*this);
    return value;
}

void CodegenVisitor::Visit(const ast::Program& program) {
    value = codegenModule.builder.getInt64(0);
    for (const auto& statement : program.Statements())
        Emit(statement);
}

void CodegenVisitor::Visit(const ast::ExpressionStatement& statement) {
    Emit(statement.Value());
}

void CodegenVisitor::Visit(const ast::Symbol& expression) {
    auto* storage = variables.at(&checked.DeclarationOf(expression));
    value         = codegenModule.builder.CreateLoad(Type(checked.TypeOf(expression)), storage, expression.Name());
}

void CodegenVisitor::Visit(const ast::Declaration& statement) {
    const auto type      = checked.DeclaredTypeOf(statement);
    llvm::Value* initial = llvm::Constant::getNullValue(Type(type));
    if (const auto* initializer = statement.Initializer()) {
        initial = Convert(Emit(*initializer), checked.TypeOf(*initializer), type);
    }
    auto& builder = codegenModule.builder;
    auto* storage = builder.CreateAlloca(Type(type), nullptr, statement.Identifier().value);
    builder.CreateStore(initial, storage);
    variables.emplace(&statement, storage);
    value = builder.getInt64(0);
}

void CodegenVisitor::Visit(const ast::Assignment& statement) {
    const auto& declaration = checked.DeclarationOf(statement);
    value                   = Convert(Emit(statement.Operand()), checked.TypeOf(statement.Operand()), checked.DeclaredTypeOf(declaration));
    codegenModule.builder.CreateStore(value, variables.at(&declaration));
}

void CodegenVisitor::Visit(const ast::Integer& expression) {
    value = llvm::ConstantInt::get(codegenModule.builder.getInt64Ty(), expression.Value());
}

void CodegenVisitor::Visit(const ast::Float& expression) {
    value = llvm::ConstantFP::get(codegenModule.builder.getDoubleTy(), expression.Value());
}

void CodegenVisitor::Visit(const ast::Unary& expression) {
    auto& builder = codegenModule.builder;
    auto* operand = Emit(expression.Operand());
    switch (expression.Operator().value) {
        case ast::UnaryOperator::Plus:
            value = operand;
            return;
        case ast::UnaryOperator::Negate:
            value = types::Floating(checked.TypeOf(expression)) ? builder.CreateFNeg(operand) : builder.CreateNeg(operand);
            return;
    }
    __builtin_unreachable();
}

void CodegenVisitor::Visit(const ast::Binary& expression) {
    auto& builder       = codegenModule.builder;
    auto* left          = Emit(expression.Left());
    auto* right         = Emit(expression.Right());
    const auto type     = checked.TypeOf(expression);
    left                = Convert(left, checked.TypeOf(expression.Left()), type);
    right               = Convert(right, checked.TypeOf(expression.Right()), type);
    const bool floating = types::Floating(type);
    switch (expression.Operator().value) {
        case ast::BinaryOperator::Add:
            value = floating ? builder.CreateFAdd(left, right) : builder.CreateAdd(left, right);
            return;
        case ast::BinaryOperator::Subtract:
            value = floating ? builder.CreateFSub(left, right) : builder.CreateSub(left, right);
            return;
        case ast::BinaryOperator::Multiply:
            value = floating ? builder.CreateFMul(left, right) : builder.CreateMul(left, right);
            return;
        case ast::BinaryOperator::Divide:
            value = floating                ? builder.CreateFDiv(left, right)
                    : types::Unsigned(type) ? builder.CreateUDiv(left, right)
                                            : builder.CreateSDiv(left, right);
            return;
        case ast::BinaryOperator::Remainder:
            value = floating                ? builder.CreateFRem(left, right)
                    : types::Unsigned(type) ? builder.CreateURem(left, right)
                                            : builder.CreateSRem(left, right);
            return;
    }
    __builtin_unreachable();
}
