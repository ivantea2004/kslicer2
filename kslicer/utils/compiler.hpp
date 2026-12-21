#pragma once
#include <filesystem>
#include <functional>
#include <vector>

namespace clang {
    class CompilerInstance;
}

namespace kslicer {

    bool has_compiler_instance();
    clang::CompilerInstance& get_compiler_instance();

    struct CompilerArgs;

    using RunCompilerHandler = std::function<void()>;
    int run_compiler(const CompilerArgs& compiler_args, RunCompilerHandler handler);

} // namespace kslicer
