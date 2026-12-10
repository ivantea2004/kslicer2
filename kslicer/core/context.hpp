#pragma once
#include "kslicer/utils/assert.hpp"
#include <clang/AST/AST.h>
#include <map>
#include <vector>
namespace kslicer {
    using namespace clang;

    struct BindingInfo {

        bool is_implicit() const { return isa<FieldDecl>(buffer); }
        const FieldDecl* as_implicit() const {
            KSLICER_ASSERT(is_implicit());
            return dyn_cast<FieldDecl>(buffer);
        }
        const ParmVarDecl* as_explicit() const {
            KSLICER_ASSERT(!is_implicit());
            return dyn_cast<ParmVarDecl>(buffer);
        }

        const DeclaratorDecl* buffer;
    };

    struct LoopInfo {

        size_t get_dimentions() const;
        size_t get_work_group_size(size_t dimention) const;
        bool is_bound_arg(const ParmVarDecl*) const;
        bool is_regular_arg(const ParmVarDecl*) const;

        std::vector<const ParmVarDecl*> bounds_args = {};
        std::vector<const VarDecl*> index_vars = {};
        std::vector<size_t> work_group_dimentions = {};
        const Stmt* body = nullptr;
    };

    struct KernelInfo {
        const CXXMethodDecl* decl = nullptr;
        std::vector<BindingInfo> bindings = {};
        std::vector<LoopInfo> loops = {};
    };

    struct ControlFunctionInfo {
        const CXXMethodDecl* decl = nullptr;
        std::vector<const CXXMemberCallExpr*> kernel_calls = {};
    };

    struct Context {

        Context(const CXXRecordDecl* class_decl);
        void dump() const;

        std::vector<KernelInfo> kernels;
        const KernelInfo* get_kernel(const CXXMethodDecl* decl) const;

        std::vector<ControlFunctionInfo> control_functions;
        const ControlFunctionInfo* get_control_function(const CXXMethodDecl* decl) const;

        std::vector<const FieldDecl*> used_uniform_fields;
        std::vector<const FieldDecl*> used_buffer_fields;
        std::vector<const FunctionDecl*> used_functions;
        std::vector<const RecordDecl*> used_structs;
        std::vector<const VarDecl*> used_global_constants;

    private:
        void add_kernel(const CXXMethodDecl* decl);
        void add_control_function(const CXXMethodDecl* decl);
        void add_field(const FieldDecl* decl);
        void add_type(QualType type);
        void add_struct(const RecordDecl* decl);
    };

} // namespace kslicer
