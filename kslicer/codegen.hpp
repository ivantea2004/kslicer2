#pragma once
#include "kslicer/core/slicing_context.hpp"
#include <clang/AST/AST.h>

namespace kslicer {
    using namespace clang;

    class Codegen {
    public:
        Codegen() = default;
        virtual ~Codegen() = default;

        std::string buffer;

        void render_type(QualType type);
        void render_variable_declaration(const VarDecl* var);
        void render_expression(const Expr* expr);
        void render_statement(const Stmt* stmt, size_t depth);
        void render_function(const FunctionDecl* function);

    protected:
        virtual void render_function_param(const ParmVarDecl* param);
        virtual void render_field_access(const MemberExpr* expr_);
        virtual void render_method_call(const CXXMemberCallExpr* expr_);

        void render_indent(size_t depth);
        void render_text(std::string str);
        void render_text(llvm::StringRef str);
        void render_text(const char*);
    };

    class ControlFunctionCodegen : public Codegen {
    public:
        ControlFunctionCodegen(const SlicingContext& info, const CXXMethodDecl* decl, size_t ds_index)
            : info_(info), decl_(decl), ds_index_(ds_index) {}

    private:
        void render_method_call(const CXXMemberCallExpr* expr) override;

        const SlicingContext& info_;
        const CXXMethodDecl* decl_;
        size_t ds_index_;
    };

    class KernelCodegen : public Codegen {
    public:
    private:
        // void render_function_param(const ParmVarDecl* param) override;
        void render_field_access(const MemberExpr* expr) override;
        void render_method_call(const CXXMemberCallExpr* expr) override;
    };

} // namespace kslicer
