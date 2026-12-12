#pragma once
// #include "kslicer/core/common_kernel_info.hpp"
// #include "kslicer/utils.hpp"
#include "kslicer/core/nd_kernel_info.hpp"
#include "kslicer/utils/assert.hpp"
#include <clang/AST/AST.h>
#include <vector>
namespace kslicer {
    using namespace clang;

    // struct BindingInfo {

    //     bool is_implicit() const { return isa<FieldDecl>(buffer); }
    //     const FieldDecl* as_implicit() const {
    //         KSLICER_ASSERT(is_implicit());
    //         return dyn_cast<FieldDecl>(buffer);
    //     }
    //     const ParmVarDecl* as_explicit() const {
    //         KSLICER_ASSERT(!is_implicit());
    //         return dyn_cast<ParmVarDecl>(buffer);
    //     }

    //     const DeclaratorDecl* buffer;
    // };

    // struct NDKernelInfo : CommonKernelInfo {

    //     size_t get_dimentions() const { return bounds_args.size(); }
    //     size_t get_work_group_size(size_t d) const {
    //         size_t s[3] = {1, 1, 1};
    //         if (get_dimentions() == 1) {
    //             s[0] = 256;
    //         } else if (get_dimentions() == 2) {
    //             s[0] = 32;
    //             s[1] = 8;
    //         } else {
    //             s[0] = 8;
    //             s[1] = 8;
    //             s[2] = 8;
    //         }
    //         return s[d];
    //     }

    //     bool is_bound_arg(const ParmVarDecl* p) const { return contains(bounds_args, p); }
    //     bool is_regular_arg(const ParmVarDecl* p) const { return !p->getType()->isPointerType() && !is_bound_arg(p);
    //     }

    //     // void use_function(const FunctionDecl* decl);
    //     // void use_type(const QualType& type);
    //     // void use_struct(const RecordDecl* decl);
    //     // void use_constant(const VarDecl* decl);
    //     // void use_field(const FieldDecl* field);

    //     std::vector<const ParmVarDecl*> bounds_args = {};
    //     std::vector<const VarDecl*> index_vars = {};
    //     std::vector<size_t> work_group_dimentions = {};
    //     const Stmt* body = nullptr;

    //     // std::vector<const FunctionDecl*> used_functions;
    //     // std::vector<const RecordDecl*> used_structs;
    //     // std::vector<const VarDecl*> used_constants;
    //     // std::vector<const FieldDecl*> used_regular_fields;
    //     // std::vector<BindingInfo> bindings;
    // };

    struct KernelFunctionInfo {
        const CXXMethodDecl* decl = nullptr;
        // std::vector<BindingInfo> bindings = {};
        std::vector<NDKernelInfo> loops = {};
    };

    struct ControlFunctionInfo {
        const CXXMethodDecl* decl = nullptr;
        std::vector<const CXXMemberCallExpr*> kernel_calls = {};
    };

    struct Context {

        Context(const CXXRecordDecl* class_decl);
        void dump() const;

        std::vector<KernelFunctionInfo> kernels;
        const KernelFunctionInfo* get_kernel(const CXXMethodDecl* decl) const;

        std::vector<ControlFunctionInfo> control_functions;
        const ControlFunctionInfo* get_control_function(const CXXMethodDecl* decl) const;

        // std::vector<const FieldDecl*> used_uniform_fields;
        // std::vector<const FieldDecl*> used_buffer_fields;
        // std::vector<const FunctionDecl*> used_functions;
        // std::vector<const RecordDecl*> used_structs;
        // std::vector<const VarDecl*> used_global_constants;

        std::vector<const FieldDecl*> all_used_regular_fields;
        std::vector<const FieldDecl*> all_used_buffer_fields;

    private:
        void add_kernel(const CXXMethodDecl* decl);
        void add_control_function(const CXXMethodDecl* decl);
        // void add_field(const FieldDecl* decl);
        // void add_type(QualType type);
        // void add_struct(const RecordDecl* decl);
    };

} // namespace kslicer
