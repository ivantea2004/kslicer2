#pragma once
#include "kslicer/utils/dump_variables.hpp"
#include <filesystem>
#include <vector>

namespace kslicer {

    struct CommandLine;

    struct Config {
        Config(const CommandLine& command_line);
        void dump() const {
            KSLICER_DUMP_VARIABLES(class_name, suffix, lowercase_suffix, shaders_directory_prefix, shader_compiler,
                                   sources, include_directories, shaders_directory);
        }

        std::string class_name;
        std::string suffix;
        std::string lowercase_suffix;
        std::string shaders_directory_prefix;
        std::string shader_compiler;
        std::vector<std::filesystem::path> sources;
        std::vector<std::filesystem::path> include_directories;
        std::filesystem::path shaders_directory;
    };

} // namespace kslicer
