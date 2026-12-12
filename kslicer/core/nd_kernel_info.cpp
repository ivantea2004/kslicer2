#include "kslicer/core/nd_kernel_info.hpp"
#include "kslicer/utils/diagnostics.hpp"
#include "kslicer/utils/match.hpp"
#include "kslicer/utils/recursive_statement_iterator.hpp"

namespace kslicer {

    NDKernelInfo::NDKernelInfo(const CXXMethodDecl* decl, const Stmt* stmt) {
        while (auto for_ = dyn_cast<ForStmt>(stmt)) {
            if (auto [index, bound] = match_kernel_for_loop(for_); index && bound) {
                index_vars.push_back(index);
                bounds_args.push_back(bound);
                auto body = for_->getBody();
                if (auto comp = dyn_cast<CompoundStmt>(body)) {
                    auto children = get_statement_children(comp);
                    if (children.size() == 1) {
                        stmt = children[0];
                    } else {
                        stmt = comp;
                        break;
                    }
                } else {
                    stmt = body;
                }
            } else {
                diagnostic(Error("expected proper for loop"), for_->getBeginLoc());
            }
        }

        for (auto i : traverse_statement(stmt)) {
            if (auto for_ = dyn_cast<ForStmt>(i)) {
                if (auto [index, bound] = match_kernel_for_loop(for_); index && bound) {
                    diagnostic(Warning("for loop looks like top level, but it is not"), for_->getBeginLoc());
                }
            }
        }

        body = stmt;

        for (size_t i = 0; i < decl->getNumParams(); ++i) {
            auto p = decl->getParamDecl(i);
            if (p->getType()->isPointerType()) {
                bindings.push_back({p});
            }
        }

        // auto traverse_function_body = [&](const Stmt* body) {
        //     for (auto i : traverse_statement(body)) {
        //         if (auto method = match_this_method_call(i)) {
        //             use_function(method);
        //         } else if (auto func = match_global_function_call(i)) {
        //             use_function(func);
        //         } else if (auto decl_ref = dyn_cast<DeclRefExpr>(i)) {
        //             use_type(decl_ref->getType().getCanonicalType());
        //             if (auto var = dyn_cast<VarDecl>(decl_ref->getDecl())) {
        //                 if (var->isConstexpr()) {
        //                     use_constant(var);
        //                 }
        //             }
        //         } else if (auto field = match_this_field_access(i)) {
        //             use_field(field);
        //         }
        //     }
        // };

        // traverse_function_body(body);

        use_all_from_statement_recursive(body);
        for (size_t i = 0; i < used_functions.size(); ++i) {
            // traverse_function_body(used_functions[i]->getBody());
            use_all_from_statement_recursive(used_functions[i]->getBody());
        }
    }

} // namespace kslicer
