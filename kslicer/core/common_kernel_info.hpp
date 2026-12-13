#pragma once
#include "kslicer/utils/assert.hpp"
#include <clang/AST/AST.h>

namespace kslicer {
    using namespace clang;

    struct CommonKernelInfo {

        void use_all_from_statement_recursive(const Stmt* stmt);

        void use_function(const FunctionDecl* decl);
        void use_type(const QualType& type);
        void use_struct(const RecordDecl* decl);
        void use_constant(const VarDecl* decl);
        void use_field(const FieldDecl* field);

        std::string name;
        std::string full_name;

        std::vector<const FunctionDecl*> used_functions;
        std::vector<const RecordDecl*> used_structs;
        std::vector<const VarDecl*> used_constants;
        std::vector<const FieldDecl*> used_regular_fields;
        std::vector<const ParmVarDecl*> used_buffer_args;
        std::vector<const FieldDecl*> used_buffer_fields;
    };

} // namespace kslicer