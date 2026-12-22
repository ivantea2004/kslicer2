#include "kslicer/core/common_kernel_info.hpp"
#include "kslicer/utils.hpp"
#include "kslicer/utils/diagnostics.hpp"
#include "kslicer/utils/match.hpp"
#include "kslicer/utils/recursive_statement_iterator.hpp"

namespace kslicer {

    void CommonKernelInfo::use_all_from_statement_recursive(const Stmt* stmt) {
        for (auto i : traverse_statement(stmt)) {
            if (auto method = match_this_method_call(i)) {
                use_function(method);
            } else if (auto func = match_global_function_call(i)) {
                use_function(func);
            } else if (auto decl_ref = dyn_cast<DeclRefExpr>(i)) {
                use_type(decl_ref->getType().getCanonicalType());
                if (auto var = dyn_cast<VarDecl>(decl_ref->getDecl())) {
                    if (var->isConstexpr()) {
                        use_constant(var);
                    }
                }
            } else if (auto field = match_this_field_access(i)) {
                use_field(field);
            }
        }
    }

    void CommonKernelInfo::use_function(const FunctionDecl* decl) {
        if (auto def = decl->getDefinition()) {
            std::string n = def->getNameAsString();
            if (n == "clamp" || n == "max" || n == "min" || n == "floor" || n == "abs" || n == "dot" || n == "length" ||
                n == "normalize" || n == "exp" || n == "sqrt" || n == "copysign" || n == "sign" || n == "pow")
                return;
            if (!contains(used_functions, def)) {
                used_functions.push_back(def);
            }
        }
    }

    void CommonKernelInfo::use_type(const QualType& type_) {
        QualType type = type_.getCanonicalType().getUnqualifiedType();
        if (auto r = type->getAsRecordDecl()) {
            auto n = r->getNameAsString();
            if (n[0] == 'f' && n[1] == 'l' && n[2] == 'o' && n[3] == 'a' && n[4] == 't')
                return;
            if (n[0] == 'i' && n[1] == 'n' && n[2] == 't')
                return;
            if (n[0] == 'u' && n[1] == 'i' && n[2] == 'n' && n[3] == 't')
                return;
            use_struct(r);
        }
    }

    void CommonKernelInfo::use_struct(const RecordDecl* decl) {
        if (auto def = decl->getDefinition()) {
            if (!contains(used_structs, decl)) {
                for (auto i : def->fields()) {
                    use_type(i->getType());
                }
                used_structs.push_back(def);
            }
        } else {
            diagnostic(Error("missing definition"), decl->getLocation());
        }
    }

    void CommonKernelInfo::use_constant(const VarDecl* decl) {
        if (auto def = decl->getDefinition()) {
            use_type(def->getType());
            if (!contains(used_constants, def)) {
                used_constants.push_back(def);
            }
        } else {
            diagnostic(Error("missing definition"), decl->getLocation());
        }
    }

    void CommonKernelInfo::use_field(const FieldDecl* field) {
        if (is_vector_specialization(field->getType())) {
            if (!contains(used_buffer_fields, field)) {
                use_type(get_vector_specialization_type(field->getType()));
                used_buffer_fields.push_back(field);
            }
        } else {
            if (!contains(used_regular_fields, field)) {
                use_type(field->getType());
                used_regular_fields.push_back(field);
            }
        }
    }
} // namespace kslicer