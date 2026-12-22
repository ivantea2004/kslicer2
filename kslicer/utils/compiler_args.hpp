#pragma once
#include <filesystem>
#include <utility>
#include <vector>

namespace kslicer {

    struct CompilerArgs {
        std::filesystem::path source;
        std::vector<std::filesystem::path> forced_includes;
        std::vector<std::pair<std::string, std::string>> defines;
        std::vector<std::filesystem::path> include_directories;
    };

} // namespace kslicer
