#pragma once
#include "kslicer/utils/assert.hpp"
#include <clang/AST/AST.h>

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

    struct CommonKernelInfo {

        void use_all_from_statement_recursive(const Stmt* stmt);

        void use_function(const FunctionDecl* decl);
        void use_type(const QualType& type);
        void use_struct(const RecordDecl* decl);
        void use_constant(const VarDecl* decl);
        void use_field(const FieldDecl* field);

        std::vector<const FunctionDecl*> used_functions;
        std::vector<const RecordDecl*> used_structs;
        std::vector<const VarDecl*> used_constants;
        std::vector<const FieldDecl*> used_regular_fields;
        std::vector<BindingInfo> bindings;
    };

} // namespace kslicer