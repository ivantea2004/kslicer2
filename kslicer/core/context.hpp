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
        std::string kernel_name;
        std::vector<BindingInfo> bindings;
    };

    struct ControlFunctionInfo {
        ControlFunctionInfo(Context& ctx, const CXXMethodDecl* decl);

        bool is_input(const ParmVarDecl* var);
        std::string get_size(const ParmVarDecl* var);

        const CXXMethodDecl* decl;
        std::vector<const ParmVarDecl*> in_out_vars;
        size_t kernel_calls_begin;
        size_t kernel_calls_end;
        std::string body;
    };

    struct Context {

        Context(const CXXRecordDecl* class_decl);
        void dump() const;

        std::vector<KernelFunctionInfo> kernels;
        const KernelFunctionInfo* get_kernel(const CXXMethodDecl* decl) const;

        std::vector<ControlFunctionInfo> control_functions;
        const ControlFunctionInfo* get_control_function(const CXXMethodDecl* decl) const;

        std::vector<KernelCallInfo> kernel_calls;

        std::vector<const FieldDecl*> all_used_regular_fields;
        std::vector<const FieldDecl*> all_used_buffer_fields;

        bool has_name_method = false;
        bool has_update_members_plain_data_method = false;
        bool has_update_members_vector_data_method = false;

    private:
        void add_kernel(const CXXMethodDecl* decl);
        void add_control_function(const CXXMethodDecl* decl);
    };

} // namespace kslicer
