#pragma once

namespace clang {

    class Stmt;
    class FunctionDecl;
    class CXXMethodDecl;
    class FieldDecl;
    class VarDecl;
    class ParmVarDecl;
    class ForStmt;

} // namespace clang

namespace kslicer {

    const clang::FunctionDecl* match_global_function_call(const clang::Stmt* stmt);
    const clang::CXXMethodDecl* match_this_method_call(const clang::Stmt* stmt);
    const clang::FieldDecl* match_this_field_access(const clang::Stmt* stmt);

    struct ThisVectorMemberMethodCall {
        const clang::FieldDecl* vector_member;
        const clang::CXXMethodDecl* method;
    };

    const ThisVectorMemberMethodCall match_this_vector_member_method_call(const clang::Stmt* stmt);

    struct MatchKernelForLoop {
        const clang::VarDecl* index_var;
        const clang::ParmVarDecl* bound_var;
    };
    MatchKernelForLoop match_kernel_for_loop(const clang::ForStmt* stmt);

} // namespace kslicer
