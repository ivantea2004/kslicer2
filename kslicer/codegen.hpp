#pragma once
#include "kslicer/core/slicing_context.hpp"
#include "kslicer/utils/assert.hpp"
#include <clang/AST/AST.h>

namespace kslicer {
    using namespace clang;

    class Codegen {
    public:
        Codegen() = default;
        virtual ~Codegen() = default;

        std::string buffer;

        std::string name_of(const ValueDecl* decl);
        std::string type_of(const ValueDecl* decl);
        std::string type_of(const Expr* expr);

        void render_type(QualType type);
        void render_variable_declaration(const VarDecl* var);
        void render_expression(const Expr* expr);
        void render_statement(const Stmt* stmt, size_t depth);
        void render_function(const FunctionDecl* function);

        virtual void render_this_method_call(const CXXMemberCallExpr* expr) = 0;
        virtual void render_this_regular_field_access(const FieldDecl* field) = 0;
        virtual void render_this_buffer_field_subscript(const FieldDecl* decl, const Expr* index) = 0;
        virtual void render_this_buffer_field_data(const FieldDecl* decl) = 0;
        virtual void render_this_buffer_field_size(const FieldDecl* decl) = 0;
        virtual void render_this_buffer_field_capacity(const FieldDecl* decl) = 0;

    protected:
        // virtual void render_field_access(const MemberExpr* expr_);
        // virtual void render_method_call(const CXXMemberCallExpr* expr_);

        void render_indent(size_t depth);
        void render_text(std::string str);
        void render_text(llvm::StringRef str);
        void render_text(const char*);
    };

    class ControlFunctionCodegen : public Codegen {
    public:
        ControlFunctionCodegen(const SlicingContext& info, const CXXMethodDecl* decl, size_t ds_index)
            : info_(info), decl_(decl), ds_index_(ds_index) {}

        void render_this_method_call(const CXXMemberCallExpr* expr) override;
        void render_this_regular_field_access(const FieldDecl* field) override {
            render_text("this->" + name_of(field));
        }
        void render_this_buffer_field_subscript(const FieldDecl* buffer, const Expr* index) override {
            render_text("this->" + name_of(buffer) + "[");
            render_expression(index);
            render_text("]");
        }
        void render_this_buffer_field_data(const FieldDecl* buffer) override {
            render_text("this->" + name_of(buffer) + ".data()");
        }
        void render_this_buffer_field_size(const FieldDecl* buffer) override {
            render_text("this->" + name_of(buffer) + ".size()");
        }
        void render_this_buffer_field_capacity(const FieldDecl* buffer) override {
            render_text("this->" + name_of(buffer) + ".capacity()");
        }

    private:
        // void render_method_call(const CXXMemberCallExpr* expr) override;

        const SlicingContext& info_;
        const CXXMethodDecl* decl_;
        size_t ds_index_;
    };

    class KernelCodegen : public Codegen {
    public:
        void render_this_method_call(const CXXMemberCallExpr* expr) override;
        void render_this_regular_field_access(const FieldDecl* field) override {
            render_text("ubo[0]." + name_of(field));
        }
        void render_this_buffer_field_subscript(const FieldDecl* buffer, const Expr* index) override {
            render_text(name_of(buffer) + "[");
            render_expression(index);
            render_text("]");
        }
        void render_this_buffer_field_data(const FieldDecl* buffer) override {
            (void)buffer;
            KSLICER_ASSERT(false);
        }
        void render_this_buffer_field_size(const FieldDecl* buffer) override {
            render_text("ubo[0]." + name_of(buffer) + "_size");
        }
        void render_this_buffer_field_capacity(const FieldDecl* buffer) override {
            render_text("ubo[0]." + name_of(buffer) + "_capacity");
        }

    private:
        // void render_function_param(const ParmVarDecl* param) override;
        // void render_field_access(const MemberExpr* expr) override;
        // void render_method_call(const CXXMemberCallExpr* expr) override;
    };

} // namespace kslicer
