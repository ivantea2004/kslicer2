#include "kslicer/core/context.hpp"
#include "kslicer/codegen.hpp"
#include "kslicer/utils.hpp"
#include "kslicer/utils/assert.hpp"
#include "kslicer/utils/diagnostics.hpp"
#include "kslicer/utils/match.hpp"
#include "kslicer/utils/recursive_statement_iterator.hpp"

namespace kslicer {

    std::string get_size_annotation(const ParmVarDecl* p) {
        std::string size_value;
        for (const AnnotateAttr* attr : p->specific_attrs<AnnotateAttr>()) {
            if (attr->getAnnotation() == StringRef{"kslicer::size"}) {
                KSLICER_ASSERT(attr->args_size() == 1);
                const StringLiteral* value = dyn_cast<StringLiteral>(*attr->args_begin());
                KSLICER_ASSERT(value);
                std::string text = get_expression_spelling(value);
                return text.substr(1, text.length() - 2);
            }
        }

        diagnostic(Error("missing size annotation"), p->getLocation());
        return "MISSING";
    }

    ControlFunctionInfo::ControlFunctionInfo(Context& ctx, const CXXMethodDecl* decl) : decl(decl) {
        kernel_calls_begin = ctx.kernel_calls.size();
        kernel_calls_end = ctx.kernel_calls.size();

        for (size_t i = 0; i < decl->getNumParams(); ++i) {
            auto p = decl->getParamDecl(i);
            if (p->getType()->isPointerType()) {
                in_out_vars.push_back(p);
            }
        }

        // for (auto stmt : traverse_statement(decl->getBody())) {
        //     if (auto method = match_this_method_call(stmt); method && ctx.get_kernel(method)) {
        //         KernelCallInfo call_info{};
        //         auto expr = dyn_cast<CXXMemberCallExpr>(stmt);
        //         const KernelFunctionInfo* kernel_function = ctx.get_kernel(method);
        //         KSLICER_ASSERT(kernel_function->loops.size() == 1);
        //         const NDKernelInfo& kernel = kernel_function->loops[0];
        //         call_info.kernel_name = kernel.name;

        //         for (size_t i = 0; i < expr->getNumArgs(); ++i) {
        //             auto arg = expr->getArg(i)->IgnoreParenImpCasts();
        //             bool arg_is_used = contains(kernel.used_buffer_args, kernel_function->decl->getParamDecl(i));
        //             if (auto [buffer, method] = match_this_vector_member_method_call(arg); buffer && method) {
        //                 if (method->getNameAsString() == "data") {
        //                     if (arg_is_used) {
        //                         call_info.bindings.push_back({BindingKind::FIELD, buffer});
        //                     }
        //                 } else {
        //                     diagnostic(Error("expected .data()"), arg->getExprLoc());
        //                 }
        //             } else if (auto ref = dyn_cast<DeclRefExpr>(arg)) {
        //                 if (auto p = dyn_cast<ParmVarDecl>(ref->getDecl())) {
        //                     if (p->getType()->isPointerType()) {
        //                         if (arg_is_used) {
        //                             call_info.bindings.push_back({BindingKind::IN_OUT, p});
        //                         }
        //                     }
        //                 }
        //             }
        //         }

        //         for (auto i : kernel.used_buffer_fields) {
        //             call_info.bindings.push_back({BindingKind::FIELD, i});
        //         }

        //         ctx.kernel_calls.push_back(call_info);
        //         kernel_calls_end++;
        //     }
        // }

        ControlFunctionCodegen codegen(ctx, *this);
        codegen.render_statement(decl->getBody(), 0);
        body = codegen.buffer;
    }

    bool ControlFunctionInfo::is_input(const ParmVarDecl* var) {
        return var->getType()->getPointeeType().hasQualifiers();
    }

    std::string ControlFunctionInfo::get_size(const ParmVarDecl* var) { return get_size_annotation(var); }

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
            if (i->getNameAsString() == "Name") {
                has_name_method = true;
            }
            if (i->getNameAsString() == "UpdateMembersPlainData") {
                has_update_members_plain_data_method = true;
            }
            if (i->getNameAsString() == "UpdateMembersVectorData") {
                has_update_members_vector_data_method = true;
            }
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
                    for (auto& k : kernels) {
                        k.loops[0].use_type(j->getType());
                    }
                    all_used_regular_fields.push_back(j);
                }
            }
            for (auto j : i.loops[0].used_buffer_fields) {
                if (!contains(all_used_buffer_fields, j)) {
                    all_used_buffer_fields.push_back(j);
                }
            }
        }

        std::sort(all_used_regular_fields.begin(), all_used_regular_fields.end(),
                  [](auto a, auto b) { return get_type_alignment(a->getType()) > get_type_alignment(b->getType()); });
    }

    void Context::add_kernel(const CXXMethodDecl* decl) {
        decl = dyn_cast<CXXMethodDecl>(decl->getDefinition());
        if (get_kernel(decl))
            return;
        KernelFunctionInfo info{decl};

        {
            auto stmts = get_statement_children(decl->getBody());
            KSLICER_ASSERT(stmts.size() == 1);
            NDKernelInfo kernel(decl, stmts[0]);
            kernel.name = decl->getNameAsString().substr(9);
            kernel.full_name = decl->getNameAsString();
            info.loops.push_back(kernel);
        }

        kernels.push_back(info);
    }

    void Context::add_control_function(const CXXMethodDecl* decl) {
        decl = dyn_cast<CXXMethodDecl>(decl->getDefinition());
        if (get_control_function(decl))
            return;
        control_functions.push_back({*this, decl});
    }

} // namespace kslicer
