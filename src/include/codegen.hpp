#pragma once

#include <llvm/IR/IRBuilder.h>
#include <llvm/IR/LLVMContext.h>
#include <llvm/IR/Module.h>
#include <llvm/IR/NoFolder.h>

#include <expected>
#include <map>
#include <string>

#include "ast.hpp"
#include "typecheck.hpp"

class CodegenModule {
    // The context must outlive the module and builder.
    llvm::LLVMContext context;

public:
    llvm::Module module;
    llvm::IRBuilder<llvm::NoFolder> builder;

    explicit CodegenModule(const std::string& name) : module(name, context), builder(context) {}

    std::expected<llvm::Function*, std::string> GenerateMain(const TypecheckedProgram& program);
    std::expected<void, std::string> WriteIR(const std::string& path) const;
};

class CodegenVisitor final : public ast::Visitor {
    llvm::Value* value = nullptr;
    std::map<const ast::Declaration*, llvm::AllocaInst*> variables;
    const TypecheckedProgram& checked;
    CodegenModule& codegenModule;

    llvm::Value* Emit(const ast::Node& node);
    llvm::Type* Type(types::NumericType type);
    llvm::Value* Convert(llvm::Value* source, types::NumericType sourceType, types::NumericType target);

public:
    CodegenVisitor(CodegenModule& codegenModule, const TypecheckedProgram& checked) : checked(checked), codegenModule(codegenModule) {}

    llvm::Value* Generate();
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
