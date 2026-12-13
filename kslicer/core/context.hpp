#pragma once
#include "kslicer/core/nd_kernel_info.hpp"
#include "kslicer/utils/assert.hpp"
#include <clang/AST/AST.h>
#include <vector>
namespace kslicer {
    using namespace clang;

    struct Context;

    struct KernelFunctionInfo {
        const CXXMethodDecl* decl = nullptr;
        std::vector<NDKernelInfo> loops = {};
    };

    enum class BindingKind { NONE, FIELD, IN_OUT };
    struct BindingInfo {
        BindingKind kind;
        const DeclaratorDecl* decl;
    };

    struct KernelCallInfo {
        const CXXMemberCallExpr* expr;
        std::vector<BindingInfo> bindings;
    };

    struct ControlFunctionInfo {
        ControlFunctionInfo(const Context& ctx, const CXXMethodDecl* decl);

        bool is_input(const ParmVarDecl* var);
        std::string get_size(const ParmVarDecl* var);

        const CXXMethodDecl* decl;
        std::vector<const ParmVarDecl*> in_out_vars;
        std::vector<KernelCallInfo> kernel_calls;
    };

    struct Context {

        Context(const CXXRecordDecl* class_decl);
        void dump() const;

        std::vector<KernelFunctionInfo> kernels;
        const KernelFunctionInfo* get_kernel(const CXXMethodDecl* decl) const;

        std::vector<ControlFunctionInfo> control_functions;
        const ControlFunctionInfo* get_control_function(const CXXMethodDecl* decl) const;

        std::vector<const FieldDecl*> all_used_regular_fields;
        std::vector<const FieldDecl*> all_used_buffer_fields;

    private:
        void add_kernel(const CXXMethodDecl* decl);
        void add_control_function(const CXXMethodDecl* decl);
    };

} // namespace kslicer
