#include "kslicer/core/slicing_context.hpp"
#include "kslicer/utils.hpp"
#include "kslicer/utils/diagnostics.hpp"
#include "kslicer/utils/match.hpp"
#include "kslicer/utils/recursive_statement_iterator.hpp"

namespace kslicer {

    const KernelInfo* SlicingContext::get_kernel(const CXXMethodDecl* decl) const {
        if (auto def = decl->getDefinition()) {
            for (const KernelInfo& kernel : kernels)
                if (kernel.decl == def)
                    return &kernel;
        }
        return nullptr;
    }

    const ControlFunctionInfo* SlicingContext::get_control_function(const CXXMethodDecl* decl) const {
        if (auto def = decl->getDefinition()) {
            for (const ControlFunctionInfo& control_function : control_functions)
                if (control_function.decl == def)
                    return &control_function;
        }
        return nullptr;
    }

    const ParmVarDecl* get_for_loop_bound(const ForStmt* stmt) {
        auto cond = stmt->getCond();
        if (auto expr = dyn_cast<BinaryOperator>(cond)) {
            auto op = expr->getOpcodeStr();
            if (op == "<") {
                auto bound = expr->getRHS()->IgnoreParenImpCasts();
                if (auto ref = dyn_cast<DeclRefExpr>(bound)) {
                    if (auto var = dyn_cast<ParmVarDecl>(ref->getDecl()))
                        return var;
                }
            }
        }
        diagnostic(Error("invalid for loop condition"), cond->getExprLoc());
        return nullptr;
    }

    void SlicingContext::dump() const {
        llvm::outs() << "Kernels (" << kernels.size() << "):\n";
        for (const KernelInfo& i : kernels) {
            llvm::outs() << i.decl->getNameAsString() << "\n";
        }

        llvm::outs() << "\nControl functions (" << control_functions.size() << "):\n";
        for (const ControlFunctionInfo& i : control_functions) {
            llvm::outs() << i.decl->getNameAsString() << "\n";
        }
    }

    SlicingContext::SlicingContext(const CXXRecordDecl* decl) {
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

        auto add_used_fields = [&](const FunctionDecl* f) {
            for (auto i : traverse_statement(f->getBody())) {
                if (auto field = match_this_field_access(i)) {
                    add_field(field);
                }
            }
        };

        for (auto f : kernels) {
            add_used_fields(f.decl);
        }

        for (auto k : kernels) {
            for (auto stmt : traverse_statement(k.decl->getBody())) {
                diagnostic(Remark("here"), stmt->getBeginLoc());
            }
        }

        for (auto f : control_functions) {
            add_used_fields(f.decl);
        }

        for (auto f : used_functions) {
            add_used_fields(f);
            for (auto stmt_ : traverse_statement(f->getBody())) {
                if (auto stmt = dyn_cast<DeclStmt>(stmt_)) {
                    for (auto decl : stmt->decls()) {
                        add_type(dyn_cast<VarDecl>(decl)->getType().getCanonicalType());
                    }
                }
                if (auto expr = dyn_cast<DeclRefExpr>(stmt_)) {
                    auto decl = expr->getDecl();
                    if (auto var = dyn_cast<VarDecl>(decl)) {
                        if (var->isConstexpr()) {
                            diagnostic(Remark("found global"), decl->getLocation());
                            for (auto i : used_global_constants) {
                                if (i == decl) {
                                    return;
                                }
                            }
                            used_global_constants.push_back(var);
                        }
                    }
                }
            }
        }

        for (auto& i : kernels) {
            for (auto j : used_buffer_fields) {
                i.bindings.push_back(j);
            }
        }

        std::sort(used_uniform_fields.begin(), used_uniform_fields.end(), [](const FieldDecl* a, const FieldDecl* b) {
            return get_type_alignment(a->getType()) > get_type_alignment(b->getType());
        });
    }

    void SlicingContext::add_kernel(const CXXMethodDecl* decl) {
        decl = dyn_cast<CXXMethodDecl>(decl->getDefinition());
        if (get_kernel(decl))
            return;
        KernelInfo info{decl};
        for (size_t i = 0; i < decl->getNumParams(); i++) {
            auto p = decl->getParamDecl(i);
            if (p->getType()->isPointerType()) {
                info.bindings.push_back(p);
            }
        }

        for (auto stmt : decl->getBody()->children()) {
            if (auto for1 = dyn_cast<ForStmt>(stmt)) {
                info.index_vars.push_back(dyn_cast<VarDecl>(dyn_cast<DeclStmt>(for1->getInit())->getSingleDecl()));
                info.bounds_args.push_back(get_for_loop_bound(for1));
                info.body = for1->getBody();
                for (auto stmt : for1->getBody()->children()) {
                    if (auto for2 = dyn_cast<ForStmt>(stmt)) {
                        info.index_vars.push_back(
                            dyn_cast<VarDecl>(dyn_cast<DeclStmt>(for2->getInit())->getSingleDecl()));
                        info.bounds_args.push_back(get_for_loop_bound(for2));
                        info.body = for2->getBody();
                        for (auto stmt : for2->getBody()->children()) {
                            if (auto for3 = dyn_cast<ForStmt>(stmt)) {
                                info.index_vars.push_back(
                                    dyn_cast<VarDecl>(dyn_cast<DeclStmt>(for3->getInit())->getSingleDecl()));
                                info.bounds_args.push_back(get_for_loop_bound(for3));
                                info.body = for3->getBody();
                            }
                        }
                    }
                }
            }
        }

        auto add_used_function = [&](auto decl) {
            if (auto def = decl->getDefinition()) {
                std::string n = def->getNameAsString();
                if (n == "clamp" || n == "max" || n == "min" || n == "floor" || n == "abs" || n == "dot" ||
                    n == "length" || n == "normalize" || n == "exp" || n == "sqrt" || n == "copysign" || n == "sign" ||
                    n == "pow")
                    return;
                for (auto i : used_functions)
                    if (i == def)
                        return;
                used_functions.push_back(def);
            }
        };

        for (auto i : traverse_statement(decl->getBody())) {
            if (auto method = match_this_method_call(i)) {
                add_used_function(method);
            }
            if (auto func = match_global_function_call(i)) {
                add_used_function(func);
            }
        }

        for (size_t i = 0; i < used_functions.size(); i++) {
            for (auto j : traverse_statement(used_functions[i]->getBody())) {
                if (auto method = match_this_method_call(j)) {
                    add_used_function(method);
                }
                if (auto func = match_global_function_call(j)) {
                    add_used_function(func);
                }
            }
        }

        kernels.push_back(info);
    }

    void SlicingContext::add_control_function(const CXXMethodDecl* decl) {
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

    void SlicingContext::add_field(const FieldDecl* decl) {
        if (is_vector_specialization(decl->getType())) {
            for (auto i : used_buffer_fields) {
                if (i == decl)
                    return;
            }
            used_buffer_fields.push_back(decl);
            add_type(get_vector_specialization_type(decl->getType()));
        } else {
            for (auto i : used_uniform_fields) {
                if (i == decl) {
                    return;
                }
            }
            used_uniform_fields.push_back(decl);
            add_type(decl->getType());
        }
    }

    void SlicingContext::add_type(QualType type) {
        if (auto r = dyn_cast<RecordDecl>(type->getAsRecordDecl())) {
            add_struct(r);
        }
    }

    void SlicingContext::add_struct(const RecordDecl* decl) {
        decl = dyn_cast<RecordDecl>(decl->getDefinition());
        {
            auto n = decl->getNameAsString();
            if (n[0] == 'f' && n[1] == 'l' && n[2] == 'o' && n[3] == 'a' && n[4] == 't')
                return;
            if (n[0] == 'i' && n[1] == 'n' && n[2] == 't')
                return;
            if (n[0] == 'u' && n[1] == 'i' && n[2] == 'n' && n[3] == 't')
                return;
        }
        llvm::outs() << "Struct: " << decl->getNameAsString() << "\n";
        for (auto i : used_structs) {
            if (i == decl) {
                return;
            }
        }
        used_structs.push_back(decl);

        for (auto i : decl->fields()) {
            add_type(i->getType());
        }
    }

} // namespace kslicer
