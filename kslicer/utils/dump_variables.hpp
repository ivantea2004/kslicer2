#pragma once
#include "kslicer/utils/assert.hpp"
#include "kslicer/utils/io.hpp"

namespace kslicer {

    template <typename T>
    void dump_variable(const std::string_view& name, const T& value) {
        llvm::outs() << name << ": " << value << "\n";
    }

    template <typename T>
    void dump_variable(const std::string_view& name, const std::vector<T>& value) {
        llvm::outs() << name << ".size(): " << value.size() << "\n";
        for (size_t i = 0; i < value.size(); ++i) {
            llvm::outs() << name << "[" << i << "]: " << value[i] << "\n";
        }
    }

    template <typename T, typename... Args>
    void dump_variables_impl(const char* names, const T& arg, const Args&... args) {
        while (std::isspace(*names)) {
            ++names;
        }
        KSLICER_ASSERT(std::isalpha(*names));
        const char* name_begin = names;
        while (*names != ',' && *names != '\0') {
            ++names;
        }
        const char* name_end = names;
        if (*names == ',') {
            ++names;
        }

        dump_variable(std::string_view(name_begin, name_end - name_begin), arg);

        if constexpr (sizeof...(args) > 0) {
            dump_variables_impl(names, args...);
        }
    }

} // namespace kslicer

#define KSLICER_DUMP_VARIABLES(...) ::kslicer::dump_variables_impl(#__VA_ARGS__, __VA_ARGS__)
