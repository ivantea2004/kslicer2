#pragma once
#include "kslicer/utils/compiler_args.hpp"
#include "kslicer/utils/dump_variables.hpp"
#include <filesystem>
#include <optional>
#include <vector>
namespace kslicer {

    struct CommandLine;

    struct Config {
        Config(const CommandLine& command_line);
        void dump() const {
            KSLICER_DUMP_VARIABLES(class_name, composition_interface, composition_implementation, mega_kernel,
                                   shader_compiler, suffix, lowercase_suffix, shaders_directory_prefix,
                                   shaders_directory, compiler_args.source, compiler_args.forced_includes,
                                   compiler_args.defines, compiler_args.include_directories);
        }

        std::string class_name;
        std::optional<std::string> composition_interface;
        std::optional<std::string> composition_implementation;
        bool mega_kernel = false;
        std::string shader_compiler;
        std::string suffix;
        std::string lowercase_suffix;
        std::string shaders_directory_prefix;
        std::filesystem::path shaders_directory;
        std::filesystem::path output_directory;
        CompilerArgs compiler_args;
    };

} // namespace kslicer
