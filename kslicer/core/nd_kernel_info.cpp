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
                used_buffer_args.push_back(p);
            }
        }

        use_all_from_statement_recursive(body);
        for (size_t i = 0; i < used_functions.size(); ++i) {
            use_all_from_statement_recursive(used_functions[i]->getBody());
        }
    }

} // namespace kslicer
