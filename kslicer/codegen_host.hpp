#pragma once
#include "kslicer/core/config.hpp"
#include "kslicer/core/slicing_context.hpp"

namespace kslicer {

    bool codegen(std::filesystem::path kslicer_directory, const Config& config, const SlicingContext& info);

}
