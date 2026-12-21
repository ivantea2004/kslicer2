#include "kslicer/core/kslicer_main.hpp"
#include "kslicer/codegen_host.hpp"
#include "kslicer/core/command_line.hpp"
#include "kslicer/core/config.hpp"
#include "kslicer/core/context.hpp"
#include "kslicer/utils.hpp"
#include "kslicer/utils/compiler.hpp"
#include "kslicer/utils/diagnostics.hpp"

namespace kslicer {

    int kslicer_main(const std::vector<std::filesystem::path>& args) {

        auto print_diagnostics_summary = []() {
            size_t warnings_count = get_warnings_count();
            size_t errors_count = get_errors_count();

            if (warnings_count > 0) {
                llvm::errs() << warnings_count << " warning" << (warnings_count > 1 ? "s" : "") << " generated.\n";
            }
            if (errors_count > 0) {
                llvm::errs() << errors_count << " error" << (errors_count > 1 ? "s" : "") << " generated.\n";
            }
        };

        CommandLine command_line(args);
        if (has_error_occured()) {
            print_diagnostics_summary();
            return 1;
        }
        command_line.dump();

        Config config(command_line);
        if (has_error_occured()) {
            print_diagnostics_summary();
            return 1;
        }
        config.dump();

        CompilerArgs compiler_args;
        compiler_args.source = config.sources[0];
        compiler_args.include_directories = config.include_directories;
        compiler_args.include_directories.push_back(command_line.kslicer_directory / "TINYSTL");

        auto run_compiler_handler = [&]() {
            if (!has_error_occured()) {
                auto decl = find_global_declaration(config.class_name);
                Context context(dyn_cast<CXXRecordDecl>(decl));
                if (!has_error_occured()) {
                    context.dump();
                    (void)codegen(command_line.kslicer_directory, config, context);
                }
            }
            print_diagnostics_summary();
        };

        return run_compiler(compiler_args, run_compiler_handler) || has_error_occured();
    }

} // namespace kslicer
