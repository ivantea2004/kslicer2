#pragma once
#include "kslicer/core/common_kernel_info.hpp"
#include "kslicer/utils.hpp"

namespace kslicer {

    struct NDKernelInfo : CommonKernelInfo {

        NDKernelInfo(const CXXMethodDecl* decl, const Stmt* stmt);

        size_t get_dimentions() const { return bounds_args.size(); }
        size_t get_work_group_size(size_t d) const {
            size_t s[3] = {1, 1, 1};
            if (get_dimentions() == 1) {
                s[0] = 256;
            } else if (get_dimentions() == 2) {
                s[0] = 32;
                s[1] = 8;
            } else {
                s[0] = 8;
                s[1] = 8;
                s[2] = 8;
            }
            return s[d];
        }

        bool is_bound_arg(const ParmVarDecl* p) const { return contains(bounds_args, p); }
        bool is_regular_arg(const ParmVarDecl* p) const { return !p->getType()->isPointerType() && !is_bound_arg(p); }

        // void use_function(const FunctionDecl* decl);
        // void use_type(const QualType& type);
        // void use_struct(const RecordDecl* decl);
        // void use_constant(const VarDecl* decl);
        // void use_field(const FieldDecl* field);

        std::vector<const ParmVarDecl*> bounds_args = {};
        std::vector<const VarDecl*> index_vars = {};
        std::vector<size_t> work_group_dimentions = {};
        const Stmt* body = nullptr;

        // std::vector<const FunctionDecl*> used_functions;
        // std::vector<const RecordDecl*> used_structs;
        // std::vector<const VarDecl*> used_constants;
        // std::vector<const FieldDecl*> used_regular_fields;
        // std::vector<BindingInfo> bindings;
    };

} // namespace kslicer