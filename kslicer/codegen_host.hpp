#pragma once
#include "kslicer/core/config.hpp"
#include "kslicer/core/context.hpp"

namespace kslicer {

    bool codegen(std::filesystem::path kslicer_directory, const Config& config, const Context& info);

}
