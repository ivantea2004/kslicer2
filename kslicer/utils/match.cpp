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

    const ThisVectorMemberMethodCall match_this_vector_member_method_call(const clang::Stmt* stmt) {
        if (auto call = dyn_cast<CXXMemberCallExpr>(stmt)) {
            if (auto field = match_this_field_access(call->getImplicitObjectArgument()->IgnoreParenImpCasts())) {
                return {field, call->getMethodDecl()};
            }
        }
        return {};
    }

    MatchKernelForLoop match_kernel_for_loop(const ForStmt* stmt) {

        if (auto init = stmt->getInit()) {
            if (auto decl = dyn_cast<DeclStmt>(init)->getSingleDecl()) {
                auto index_var = dyn_cast<VarDecl>(decl);
                if (auto cond = stmt->getCond()) {
                    if (auto bin = dyn_cast<BinaryOperator>(cond)) {
                        if (bin->getOpcodeStr() == "<") {
                            auto bound_expr = bin->getRHS()->IgnoreParenImpCasts();
                            if (auto ref = dyn_cast<DeclRefExpr>(bound_expr)) {
                                auto bound_var = dyn_cast<ParmVarDecl>(ref->getDecl());
                                return {index_var, bound_var};
                            }
                        }
                    }
                }
            }
        }

        return {};
    }

} // namespace kslicer
