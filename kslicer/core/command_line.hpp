#pragma once
#include "kslicer/utils/command_line_parser.hpp"
#include "kslicer/utils/dump_variables.hpp"
#include <filesystem>
#include <optional>
#include <vector>

namespace kslicer {

    struct CommandLine {
        CommandLine(const std::vector<std::filesystem::path>& args) {
            CommandLineParser parser;
            parser.add_option("-selfdir", kslicer_directory);
            parser.add_option("-config", config_path);
            parser.add_flag("--verbose", verbose);
            parser.add_option("-shaderCC", shader_compiler);
            parser.add_option("-megakernel", mega_kernel);
            parser.add_option("-composInterface", composition_interface);
            parser.add_option("-composImplementation", composition_implementation);
            parser.parse(args);
        }
        void dump() const {
            KSLICER_DUMP_VARIABLES(kslicer_directory, config_path, verbose, shader_compiler, mega_kernel,
                                   composition_interface, composition_implementation);
        }

        std::filesystem::path kslicer_directory;
        std::filesystem::path config_path;
        bool verbose = false;
        std::optional<std::string> shader_compiler;
        std::optional<bool> mega_kernel = false;
        std::optional<std::string> composition_interface;
        std::optional<std::string> composition_implementation;
    };

} // namespace kslicer
