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

        CommandLine command_line{};
        if (!command_line.from_args(args)) {
            return 1;
        }
        command_line.dump();

        Config config;
        if (!config.from_file(command_line.config_path)) {
            return 1;
        }
        config.shader_compiler = command_line.shader_compiler.value_or(config.shader_compiler);
        config.dump();

        CompilerArgs compiler_args;
        compiler_args.source = config.sources[0];
        compiler_args.include_directories = config.include_directories;
        compiler_args.include_directories.push_back(command_line.kslicer_directory / "TINYSTL");

        auto run_compiler_handler = [&]() {
            auto decl = find_global_declaration(config.class_name);
            Context class_info(dyn_cast<CXXRecordDecl>(decl));
            class_info.dump();

            (void)codegen(command_line.kslicer_directory, config, class_info);

            size_t warnings_count = get_warnings_count();
            size_t errors_count = get_errors_count();

            if (warnings_count > 0) {
                llvm::errs() << warnings_count << " warning" << (warnings_count > 1 ? "s" : "") << " generated.\n";
            }
            if (errors_count > 0) {
                llvm::errs() << errors_count << " error" << (errors_count > 1 ? "s" : "") << " generated.\n";
            }
        };

        return run_compiler(compiler_args, run_compiler_handler) || has_error_occured();
    }

} // namespace kslicer
