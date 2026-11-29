#pragma once

namespace clang {

    class Stmt;
    class FunctionDecl;
    class CXXMethodDecl;
    class FieldDecl;

} // namespace clang

namespace kslicer {

    const clang::FunctionDecl* match_global_function_call(const clang::Stmt* stmt);
    const clang::CXXMethodDecl* match_this_method_call(const clang::Stmt* stmt);
    const clang::FieldDecl* match_this_field_access(const clang::Stmt* stmt);

} // namespace kslicer
