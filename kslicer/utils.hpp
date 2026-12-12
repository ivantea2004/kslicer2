#pragma once
#include <clang/AST/AST.h>
#include <functional>
#include <llvm/Support/raw_ostream.h>
#include <string>
#include <vector>

namespace clang {
    class CompilerInstance;
} // namespace clang

namespace kslicer {
    using namespace clang;

    template <typename T>
    bool contains(const std::vector<T>& v, const T& x) {
        for (const T& i : v) {
            if (i == x) {
                return true;
            }
        }
        return false;
    }

    std::string string_from_source_range(SourceRange range);
    const NamedDecl* find_global_declaration(std::string name);

    // https://stackoverflow.com/questions/874134/find-out-if-string-ends-with-another-string-in-c
    bool starts_with(std::string_view str, std::string_view prefix);
    bool ends_with(std::string_view str, std::string_view suffix);

    bool is_vector_specialization(QualType type);
    QualType get_vector_specialization_type(QualType type);

    std::string render_type_name(QualType type);
    size_t get_type_array_size(QualType type);
    bool is_builtin_type(QualType type);
    size_t get_type_alignment(QualType type);

    size_t get_type_alignment(QualType type);

} // namespace kslicer
