#pragma once
#include <filesystem>
#include <functional>
#include <vector>

namespace kslicer {

    struct CompilerArgs {
        std::filesystem::path source;
        std::vector<std::filesystem::path> include_directories;
    };

} // namespace kslicer
