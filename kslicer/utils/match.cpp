#include "kslicer/utils/match.hpp"
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>

namespace kslicer {
    using namespace clang;

    const clang::FunctionDecl* match_global_function_call(const clang::Stmt* stmt) {
        if (auto expr = dyn_cast<CallExpr>(stmt)) {
            if (!(isa<CXXMemberCallExpr>(expr) || isa<CXXOperatorCallExpr>(expr))) {
                return dyn_cast<FunctionDecl>(expr->getCalleeDecl());
            }
        }
        return nullptr;
    }
    const clang::CXXMethodDecl* match_this_method_call(const clang::Stmt* stmt) {
        if (auto expr = dyn_cast<CXXMemberCallExpr>(stmt)) {
            if (auto method = expr->getMethodDecl()) {
                if (isa<CXXThisExpr>(expr->getImplicitObjectArgument())) {
                    return method;
                }
            }
        }
        return nullptr;
    }
    const clang::FieldDecl* match_this_field_access(const clang::Stmt* stmt) {
        if (auto expr = dyn_cast<MemberExpr>(stmt)) {
            if (auto field = dyn_cast<FieldDecl>(expr->getMemberDecl())) {
                if (isa<CXXThisExpr>(expr->getBase())) {
                    return field;
                }
            }
        }
        return nullptr;
    }

} // namespace kslicer
