#include "kslicer/core/context.hpp"
#include "kslicer/utils.hpp"
#include "kslicer/utils/assert.hpp"
#include "kslicer/utils/diagnostics.hpp"
#include "kslicer/utils/match.hpp"
#include "kslicer/utils/recursive_statement_iterator.hpp"

namespace kslicer {

    const KernelFunctionInfo* Context::get_kernel(const CXXMethodDecl* decl) const {
        if (auto def = decl->getDefinition()) {
            for (const KernelFunctionInfo& kernel : kernels)
                if (kernel.decl == def)
                    return &kernel;
        }
        return nullptr;
    }

    const ControlFunctionInfo* Context::get_control_function(const CXXMethodDecl* decl) const {
        if (auto def = decl->getDefinition()) {
            for (const ControlFunctionInfo& control_function : control_functions)
                if (control_function.decl == def)
                    return &control_function;
        }
        return nullptr;
    }

    void Context::dump() const {
        llvm::outs() << "Kernels (" << kernels.size() << "):\n";
        for (const KernelFunctionInfo& i : kernels) {
            llvm::outs() << i.decl->getNameAsString() << "\n";
        }

        llvm::outs() << "\nControl functions (" << control_functions.size() << "):\n";
        for (const ControlFunctionInfo& i : control_functions) {
            llvm::outs() << i.decl->getNameAsString() << "\n";
        }
    }

    Context::Context(const CXXRecordDecl* decl) {
        for (auto i : decl->methods()) {
            if (i->getNameAsString().substr(0, 6) == "kernel") {
                add_kernel(i);
            }
        }

        for (auto i : decl->methods()) {
            if (auto def = i->getDefinition()) {
                bool is_control = false;
                for (auto j : traverse_statement(def->getBody())) {
                    if (auto method = match_this_method_call(j)) {
                        if (get_kernel(method)) {
                            is_control = true;
                        }
                    }
                }
                if (is_control)
                    add_control_function(i);
            }
        }

        for (auto i : kernels) {
            KSLICER_ASSERT(i.loops.size() == 1);
            for (auto j : i.loops[0].used_regular_fields) {
                if (!contains(all_used_regular_fields, j)) {
                    all_used_regular_fields.push_back(j);
                }
            }
            for (auto j : i.loops[0].bindings) {
                if (j.is_implicit()) {
                    if (!contains(all_used_buffer_fields, j.as_implicit())) {
                        all_used_buffer_fields.push_back(j.as_implicit());
                    }
                }
            }
        }
    }

    void Context::add_kernel(const CXXMethodDecl* decl) {
        decl = dyn_cast<CXXMethodDecl>(decl->getDefinition());
        if (get_kernel(decl))
            return;
        KernelFunctionInfo info{decl};

        {
            auto loops = get_statement_children(decl->getBody());
            for (auto stmt : loops) {
                NDKernelInfo loop_info(decl, stmt);
                info.loops.push_back(loop_info);
            }
        }

        kernels.push_back(info);
    }

    void Context::add_control_function(const CXXMethodDecl* decl) {
        decl = dyn_cast<CXXMethodDecl>(decl->getDefinition());
        if (get_control_function(decl))
            return;
        ControlFunctionInfo info{decl};

        for (auto stmt : traverse_statement(decl->getBody())) {
            if (auto method = match_this_method_call(stmt); method && get_kernel(method)) {
                info.kernel_calls.push_back(dyn_cast<CXXMemberCallExpr>(stmt));
            }
        }

        control_functions.push_back(info);
    }

} // namespace kslicer
