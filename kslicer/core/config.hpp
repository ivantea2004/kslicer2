#pragma once
#include "kslicer/utils/compiler_args.hpp"
#include "kslicer/utils/dump_variables.hpp"
#include <filesystem>
#include <vector>

namespace kslicer {

    struct CommandLine;

    struct Config {
        Config(const CommandLine& command_line);
        void dump() const {
            KSLICER_DUMP_VARIABLES(class_name, suffix, lowercase_suffix, shaders_directory_prefix, shader_compiler,
                                   shaders_directory, compiler_args.source, compiler_args.include_directories);
        }

        std::string class_name;
        std::string suffix;
        std::string lowercase_suffix;
        std::string shaders_directory_prefix;
        std::string shader_compiler;
        std::filesystem::path shaders_directory;
        CompilerArgs compiler_args;
    };

} // namespace kslicer
