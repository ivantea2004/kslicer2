#include "kslicer/codegen.hpp"
#include "kslicer/utils.hpp"
#include "kslicer/utils/assert.hpp"
#include "kslicer/utils/diagnostics.hpp"
#include "kslicer/utils/match.hpp"

namespace kslicer {
    std::string Codegen::name_of(const ValueDecl* decl) { return decl->getNameAsString(); }

    void Codegen::render_indent(size_t depth) {
        for (size_t i = 0; i < depth; i++) {
            render_text("    ");
        }
    }

    void Codegen::render_text(std::string str) { buffer += str; }

    void Codegen::render_text(llvm::StringRef str) { render_text(std::string(str.begin(), str.end())); }

    void Codegen::render_text(const char* str) { render_text(std::string(str)); }

    void Codegen::render_type(QualType type) { render_text(render_type_name(type)); }

    // void Codegen::render_method_call(const CXXMemberCallExpr* expr) {
    //     if (auto method = match_this_method_call(expr)) {

    //     } else {

    //     }
    //     if (!dyn_cast<CXXThisExpr>(expr->getImplicitObjectArgument())) {
    //         render_expression(expr->getImplicitObjectArgument());
    //         render_text(".");
    //     }
    //     render_text(expr->getMethodDecl()->getNameAsString());
    //     render_text("(");
    //     for (size_t i = 0; i < expr->getNumArgs(); i++) {
    //         render_expression(expr->getArg(i));
    //         if (i < expr->getNumArgs() - 1)
    //             render_text(", ");
    //     }
    //     render_text(")");
    // }

    // void Codegen::render_field_access(const MemberExpr* expr) {
    //     if (dyn_cast<CXXThisExpr>(expr->getBase())) {
    //         render_text(expr->getMemberDecl()->getNameAsString());
    //     } else {
    //         render_expression(expr->getBase());
    //         std::string field_name = expr->getMemberDecl()->getNameAsString();
    //         if (field_name.length() > 0) {
    //             render_text(".");
    //             render_text(field_name);
    //         }
    //     }
    // }

    void Codegen::render_function(const FunctionDecl* function) {
        render_type(function->getReturnType());
        render_text(" ");
        render_text(function->getNameAsString());
        render_text("(");
        for (size_t i = 0; i < function->getNumParams(); i++) {
            auto decl = function->getParamDecl(i);
            // if (decl->getOriginalType()->isArrayType()) {
            // note_found(decl->getLocation(), "array arg!");
            // }
            render_type(decl->getOriginalType());
            render_text(" ");
            render_text(decl->getNameAsString());
            if (decl->getOriginalType()->isArrayType()) {
                render_text("[");
                render_text(std::to_string(get_type_array_size(decl->getOriginalType())));
                render_text("]");
            }
            if (i < function->getNumParams() - 1)
                render_text(", ");
        }
        render_text(")\n");
        KSLICER_ASSERT(function->getBody());
        render_statement(function->getBody(), 0);
    }

    void Codegen::render_variable_declaration(const VarDecl* var) {
        render_type(var->getType());
        render_text(" ");
        render_text(var->getNameAsString());
        if (var->getType()->isArrayType()) {
            render_text("[");
            render_text(std::to_string(get_type_array_size(var->getType())));
            render_text("]");
        }
        if (var->getInit()) {
            render_text(" = ");
            render_expression(var->getInit());
        }
    }

    void Codegen::render_statement(const Stmt* stmt_, size_t depth) {
        if (auto stmt = dyn_cast<CompoundStmt>(stmt_)) {
            render_indent(depth);
            render_text("{\n");
            for (auto i : stmt->children()) {
                render_statement(i, depth + 1);
            }
            render_indent(depth);
            render_text("}\n");
        } else if (auto stmt = dyn_cast<Expr>(stmt_)) {
            render_indent(depth);
            render_expression(stmt);
            render_text(";\n");
        } else if (auto stmt = dyn_cast<DeclStmt>(stmt_)) {
            for (auto decl : stmt->getDeclGroup()) {
                auto var = dyn_cast<VarDecl>(decl);
                KSLICER_ASSERT(var);
                render_indent(depth);
                render_variable_declaration(var);
                render_text(";\n");
            }
        } else if (auto stmt = dyn_cast<IfStmt>(stmt_)) {
            render_indent(depth);
            render_text("if (");
            render_expression(stmt->getCond());
            render_text(")\n");
            render_statement(stmt->getThen(), depth);
            if (stmt->getElse()) {
                render_indent(depth);
                render_text("else\n");
                render_statement(stmt->getElse(), depth);
            }
        } else if (auto stmt = dyn_cast<WhileStmt>(stmt_)) {
            render_indent(depth);
            render_text("while (");
            render_expression(stmt->getCond());
            render_text(")\n");
            render_statement(stmt->getBody(), depth);
        } else if (auto stmt = dyn_cast<ForStmt>(stmt_)) {
            render_indent(depth);
            render_text("for (");
            if (auto init = stmt->getInit()) {
                if (auto expr = dyn_cast<Expr>(init)) {
                    render_expression(expr);
                } else if (auto decl_stmt = dyn_cast<DeclStmt>(init)) {
                    if (decl_stmt->isSingleDecl()) {
                        auto decl = decl_stmt->getSingleDecl();
                        auto var = dyn_cast<VarDecl>(decl);
                        KSLICER_ASSERT(var);
                        render_variable_declaration(var);
                    } else {
                        diagnostic(Error("expected single declaration"), decl_stmt->getBeginLoc());
                    }
                } else {
                    diagnostic(Error("expected expression or declaration"), init->getBeginLoc());
                }
            }
            render_text("; ");
            render_expression(stmt->getCond());
            render_text("; ");
            render_expression(stmt->getInc());
            render_text(")\n");
            render_statement(stmt->getBody(), depth);
        } else if (dyn_cast<BreakStmt>(stmt_)) {
            render_indent(depth);
            render_text("break;\n");
        } else if (dyn_cast<ContinueStmt>(stmt_)) {
            render_indent(depth);
            render_text("continue;\n");
        } else if (auto stmt = dyn_cast<ReturnStmt>(stmt_)) {
            render_indent(depth);
            render_text("return ");
            if (stmt->getRetValue())
                render_expression(stmt->getRetValue());
            render_text(";\n");
        } else if (auto stmt = dyn_cast<SwitchStmt>(stmt_)) {
            render_indent(depth);
            render_text("switch(");
            render_expression(stmt->getCond());
            render_text(")\n");
            render_statement(stmt->getBody(), depth);
        } else if (auto stmt = dyn_cast<CaseStmt>(stmt_)) {
            render_indent(depth);
            render_text("case ");
            render_expression(stmt->getLHS());
            render_text(":\n");
            render_statement(stmt->getSubStmt(), depth);
        } else if (auto stmt = dyn_cast<DefaultStmt>(stmt_)) {
            render_indent(depth);
            render_text("default:\n");
            render_statement(stmt->getSubStmt(), depth);
        } else {
            diagnostic(Error("unknown statement class %0"), stmt->getBeginLoc()) << stmt->getStmtClassName();
        }
    }

    void Codegen::render_expression(const Expr* expr_) {
        if (auto expr = dyn_cast<ExprWithCleanups>(expr_)) {
            if (expr->getNumObjects() > 0) {
                diagnostic(Error("destructors should be called to destroy temporary objects created during expression"),
                           expr->getExprLoc());
            }
            render_expression(expr->getSubExpr());
        } else if (auto expr = dyn_cast<FullExpr>(expr_)) {
            render_expression(expr->getSubExpr());
        } else if (auto expr = dyn_cast<ImplicitCastExpr>(expr_)) {
            // Ignoring implicit casts
            return render_expression(expr->getSubExpr());
        } else if (auto expr = dyn_cast<MaterializeTemporaryExpr>(expr_)) {
            // I don't know what it is...
            diagnostic(Remark("temporary is materialized here"), expr->getExprLoc());
            return render_expression(expr->getSubExpr());
        } else if (auto expr = dyn_cast<ParenExpr>(expr_)) {
            render_text("(");
            render_expression(expr->getSubExpr());
            render_text(")");
        } else if (auto expr = dyn_cast<CStyleCastExpr>(expr_)) {
            render_text("(");
            render_type(expr->getType());
            render_text(")");
            render_expression(expr->getSubExpr());
        } else if (auto expr = dyn_cast<CXXFunctionalCastExpr>(expr_)) {
            render_text("(");
            render_type(expr->getType());
            render_text(")");
            render_expression(expr->getSubExpr());
        } else if (auto expr = dyn_cast<CXXConstructExpr>(expr_)) {
            if (expr->getNumArgs() == 0) {
                std::string s = render_type_name(expr->getType());
                if (s == "float2")
                    render_text("float2(0, 0)");
                else if (s == "float3")
                    render_text("float3(0, 0, 0)");
                else if (s == "float4")
                    render_text("float4(0, 0, 0, 0)");
                else {
                    render_text("{}");
                }
            } else {
                render_type(expr->getType());
                render_text("(");
                for (size_t i = 0; i < expr->getNumArgs(); i++) {
                    render_expression(expr->getArg(i));
                    if (i < expr->getNumArgs() - 1)
                        render_text(", ");
                }
                render_text(")");
            }
        } else if (auto expr = dyn_cast<BinaryOperator>(expr_)) {
            render_expression(expr->getLHS());
            render_text(" ");
            render_text(BinaryOperator::getOpcodeStr(expr->getOpcode()));
            render_text(" ");
            render_expression(expr->getRHS());
        } else if (auto expr = dyn_cast<UnaryOperator>(expr_)) {
            if (expr->isPostfix()) {
                render_expression(expr->getSubExpr());
                render_text(UnaryOperator::getOpcodeStr(expr->getOpcode()));
            } else {
                render_text(UnaryOperator::getOpcodeStr(expr->getOpcode()));
                render_expression(expr->getSubExpr());
            }
        } else if (auto expr = dyn_cast<CXXOperatorCallExpr>(expr_)) {
            // note_found(expr->getExprLoc(), "here");
            if (expr->getNumArgs() == 1) {
                std::string s = getOperatorSpelling(expr->getOperator());
                if (s == "+" || s == "-") {
                    render_text(s);
                    render_expression(expr->getArg(0));
                } else {
                    diagnostic(Error("unknown overloaded operator"), expr->getExprLoc());
                }
            } else {
                KSLICER_ASSERT(expr->getNumArgs() == 2);
                std::string s = getOperatorSpelling(expr->getOperator());

                std::string known_binary_operators[] = {
                    "=", "+", "-", "*", "/", "+=", "-=", "*=", "/=", "&", "|", "<<", ">>"};

                if (std::find(std::begin(known_binary_operators), std::end(known_binary_operators), s) !=
                    std::end(known_binary_operators)) {
                    render_expression(expr->getArg(0));
                    render_text(" ");
                    render_text(s);
                    render_text(" ");
                    render_expression(expr->getArg(1));
                } else if (s == "[]") {
                    auto this_buffer = dyn_cast<MemberExpr>(expr->getArg(0));
                    KSLICER_ASSERT(this_buffer);
                    if (auto buffer = match_this_field_access(this_buffer)) {
                        render_this_buffer_field_subscript(buffer, expr->getArg(1));
                    } else {
                        diagnostic(Error("expected this->buffer"), this_buffer->getExprLoc());
                    }
                    // render_expression(expr->getArg(0));
                    // render_text("[");
                    // render_expression(expr->getArg(1));
                    // render_text("]");
                } else {
                    diagnostic(Error("unknown overloaded operator"), expr->getExprLoc());
                }
            }
        } else if (auto expr = dyn_cast<ArraySubscriptExpr>(expr_)) {
            render_expression(expr->getBase());
            render_text("[");
            render_expression(expr->getIdx());
            render_text("]");
        } else if (auto expr = dyn_cast<ConditionalOperator>(expr_)) {
            render_expression(expr->getCond());
            render_text(" ? ");
            render_expression(expr->getTrueExpr());
            render_text(" : ");
            render_expression(expr->getFalseExpr());
        } else if (auto expr = dyn_cast<IntegerLiteral>(expr_)) {
            render_text(string_from_source_range(expr->getSourceRange()));
        } else if (auto expr = dyn_cast<FloatingLiteral>(expr_)) {
            render_text(string_from_source_range(expr->getSourceRange()));
        } else if (auto expr = dyn_cast<CXXBoolLiteralExpr>(expr_)) {
            render_text(string_from_source_range(expr->getSourceRange()));
        } else if (auto expr = dyn_cast<DeclRefExpr>(expr_)) {
            auto decl = expr->getDecl();
            // if (decl->getDeclContext() == compiler_instance->getASTContext().getTranslationUnitDecl()) {
            //     bool found = false;
            //     for (auto i : globals)
            //         if (i == decl)
            //             found = true;
            //     if (!found)
            //         globals.push_back(dyn_cast<VarDecl>(decl));
            // }
            // if (auto param = dyn_cast<ParmVarDecl>(decl))
            //     render_function_param(param);
            // else
            render_text(decl->getNameAsString());
        } else if (auto expr = dyn_cast<MemberExpr>(expr_)) {
            if (auto field = match_this_field_access(expr)) {
                render_this_regular_field_access(field);
            } else {
                render_expression(expr->getBase());
                if (expr->getMemberDecl()->getNameAsString().length() > 0) {
                    render_text(".");
                    render_text(expr->getMemberDecl()->getNameAsString());
                }
            }
            // render_field_access(expr);
            // if (dyn_cast<CXXThisExpr>(expr->getBase())) {
            //     if (expr->getMemberDecl()->getType().getAsString({{}}).find("vector") != std::string::npos)
            //         render_text(resolve_buffer_member(expr->getMemberDecl()->getNameAsString()));
            //     else
            //         render_text(resolve_uniform_member(expr->getMemberDecl()->getNameAsString()));
            // } else {
            //     render_expression(expr->getBase());
            //     // Accessing anonimous unions inside structs
            //     if (expr->getMemberDecl()->getNameAsString().length() > 0) {
            //         render_text(".");
            //         render_text(expr->getMemberDecl()->getNameAsString());
            //     }
            // }
        } else if (auto expr = dyn_cast<CXXMemberCallExpr>(expr_)) {
            if (match_this_method_call(expr)) {
                render_this_method_call(expr);
            } else if (auto [buffer, method] = match_this_vector_member_method_call(expr); buffer && method) {
                std::string name = method->getNameAsString();
                if (name == "data") {
                    render_this_buffer_field_data(buffer);
                } else if (name == "size") {
                    render_this_buffer_field_size(buffer);
                } else if (name == "capacity") {
                    render_this_buffer_field_capacity(buffer);
                } else {
                    diagnostic(Error("expected .data(), .size() or .capacity()"), expr->getExprLoc());
                }
            } else {
                diagnostic(Error("expected this->method() or this->buffer.method()"), expr->getExprLoc());
            }
            // render_method_call(expr);
            // if (context != Context::CONTROL_FUNCTION && expr->getMethodDecl()->getNameAsString() == "size") {
            //     render_expression(expr->getImplicitObjectArgument());
            //     render_text(resolve_uniform_member(
            //         dyn_cast<MemberExpr>(expr->getImplicitObjectArgument())->getMemberDecl()->getNameAsString()));
            //     render_text("_size");
            // } else {
            //     if (!dyn_cast<CXXThisExpr>(expr->getImplicitObjectArgument())) {
            //         if (context == Context::CONTROL_FUNCTION) {
            //             render_expression(expr->getImplicitObjectArgument());
            //             render_text(".");
            //         } else {
            //             error_can_only_call_methods_of_this(expr);
            //         }
            //     }

            //     if (context == Context::CONTROL_FUNCTION &&
            //     dyn_cast<CXXThisExpr>(expr->getImplicitObjectArgument()))
            //     {

            //         render_text("CALL_KERNEL(");
            //         render_text(expr->getMethodDecl()->getNameAsString());
            //         render_text(")");
            //     } else {

            //         render_text(expr->getMethodDecl()->getNameAsString());
            //         render_text("(");
            //         for (int i = 0; i < expr->getNumArgs(); i++) {
            //             render_expression(expr->getArg(i));
            //             if (i < expr->getNumArgs() - 1)
            //                 render_text(", ");
            //         }
            //         render_text(")");
            //     }
            // }
        } else if (auto expr = dyn_cast<CallExpr>(expr_)) {
            auto func = dyn_cast<FunctionDecl>(expr->getCalleeDecl());
            KSLICER_ASSERT(func);
            if (func->getNameAsString() == "__builtin_popcount") {
                render_text("countbits");
            } else {
                render_text(func->getNameAsString());
            }
            render_text("(");
            for (size_t i = 0; i < expr->getNumArgs(); i++) {
                render_expression(expr->getArg(i));
                if (i < expr->getNumArgs() - 1)
                    render_text(", ");
            }
            render_text(")");
        } else if (auto expr = dyn_cast<InitListExpr>(expr_)) {
            render_text("{");
            for (size_t i = 0; i < expr->getNumInits(); i++) {
                auto init = expr->getInit(i);
                render_expression(init);
                if (i < expr->getNumInits() - 1)
                    render_text(", ");
            }
            render_text("}");
        } else {
            diagnostic(Error("unknown expression class %0"), expr->getExprLoc()) << expr->getStmtClassName();
        }
    }

    void ControlFunctionCodegen::render_this_method_call(const CXXMemberCallExpr* expr) {

        const ControlFunctionInfo* control_function = info_.get_control_function(decl_);
        bool is_kernel_call = false;

        for (auto i : control_function->kernel_calls) {
            if (i == expr) {
                is_kernel_call = true;
                const KernelInfo* kernel = info_.get_kernel(expr->getMethodDecl());
                size_t ds_index = ds_index_++;

                /*

                 {
                    vkCmdBindDescriptorSets(a_commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE,
                RaymarchGrid_BresenhamLayout, 0, 1, &m_allGeneratedDS[5], 0, nullptr);
                    RaymarchGrid_BresenhamCmd(m_packedXY_width * m_packedXY_height, sample %m_preset.spp,
                m_colorBuffer.data()); vkCmdPipelineBarrier(m_currCmdBuffer, prevStageBits,
                VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &memoryBarrier, 0, nullptr, 0, nullptr); prevStageBits =
                VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
                }
                */
                render_text("{ ");
                render_text("vkCmdBindDescriptorSets(a_commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, ");
                render_text(kernel->decl->getNameAsString().substr(9) + "Layout");
                render_text(", 0, 1, &m_allGeneratedDS[");
                render_text(std::to_string(ds_index));
                render_text("], 0, nullptr);");

                render_text(kernel->decl->getNameAsString().substr(9) + "Cmd");
                render_text("(");
                for (size_t i = 0; i < expr->getNumArgs(); i++) {
                    render_expression(expr->getArg(i));
                    if (i < expr->getNumArgs() - 1)
                        render_text(", ");
                }
                render_text(")");
                render_text(";");
                render_text("vkCmdPipelineBarrier(m_currCmdBuffer, prevStageBits,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, "
                            "0, 1, &memoryBarrier, 0, nullptr, 0, nullptr);");
                render_text("prevStageBits = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;");
                render_text("}");

                break;
            }
        }
        if (!is_kernel_call) {
            render_text("this->");
            render_text(expr->getMethodDecl()->getNameAsString());
            render_text("(");
            for (size_t i = 0; i < expr->getNumArgs(); ++i) {
                render_expression(expr->getArg(i));
                render_text(i + 1 < expr->getNumArgs() ? ", " : "");
            }
            render_text(")");
        }
    }

    // void ControlFunctionCodegen::render_this_regular_field_access(const FieldDecl* field) {
    //     render_text("this->" + field->getNameAsString());
    // }

    // void ControlFunctionCodegen::render_this_buffer_field_subscript(const FieldDecl* field, const Expr* index) {
    //     render_text("this->" + field->getNameAsString() + "[");
    //     render_expression(index);
    //     render_text("]");
    // }

    // void ControlFunctionCodegen::render_this_buffer_field_data(const FieldDecl* field) {
    //     render_text("this->" + field->getNameAsString() + ".data()");
    // }

    // void ControlFunctionCodegen::render_this_buffer_field_size(const FieldDecl* field) {
    //     render_text("this->" + field->getNameAsString() + ".size()");
    // }

    // void ControlFunctionCodegen::render_this_buffer_field_capacity(const FieldDecl* field) {
    //     render_text("this->" + field->getNameAsString() + ".capacity()");
    // }

    void KernelCodegen::render_this_method_call(const CXXMemberCallExpr* expr) {
        render_text(expr->getMethodDecl()->getNameAsString());
        render_text("(");
        for (size_t i = 0; i < expr->getNumArgs(); ++i) {
            render_expression(expr->getArg(i));
            render_text(i + 1 < expr->getNumArgs() ? ", " : "");
        }
        render_text(")");
    }

    // void KernelCodegen::render_this_regular_field_access(const FieldDecl* field) {
    //     render_text("ubo[0]." + field->getNameAsString());
    // }

    // void KernelCodegen::render_this_buffer_field_subscript(const FieldDecl* field, const Expr* index) {
    //     render_text(field->getNameAsString() + "[");
    //     render_expression(index);
    //     render_text("]");
    // }

    // void KernelCodegen::render_this_buffer_field_data(const FieldDecl* field) {
    //     (void)field;
    //     KSLICER_ASSERT(false);
    // }

    // void KernelCodegen::render_this_buffer_field_size(const FieldDecl* field) {
    //     render_text("ubo[0]." + field->getNameAsString() + "_size");
    // }

    // void KernelCodegen::render_this_buffer_field_capacity(const FieldDecl* field) {
    //     render_text("ubo[0]." + field->getNameAsString() + "_capacity");
    // }

    // void ControlFunctionCodegen::render_method_call(const CXXMemberCallExpr* expr) {
    //     const ControlFunctionInfo* control_function = info_.get_control_function(decl_);
    //     bool is_kernel_call = false;

    //     for (auto i : control_function->kernel_calls) {
    //         if (i == expr) {
    //             is_kernel_call = true;
    //             const KernelInfo* kernel = info_.get_kernel(expr->getMethodDecl());
    //             size_t ds_index = ds_index_++;

    //             /*

    //              {
    //                 vkCmdBindDescriptorSets(a_commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE,
    //             RaymarchGrid_BresenhamLayout, 0, 1, &m_allGeneratedDS[5], 0, nullptr);
    //                 RaymarchGrid_BresenhamCmd(m_packedXY_width * m_packedXY_height, sample %m_preset.spp,
    //             m_colorBuffer.data()); vkCmdPipelineBarrier(m_currCmdBuffer, prevStageBits,
    //             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &memoryBarrier, 0, nullptr, 0, nullptr); prevStageBits =
    //             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    //             }
    //             */
    //             render_text("{ ");
    //             render_text("vkCmdBindDescriptorSets(a_commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, ");
    //             render_text(kernel->decl->getNameAsString().substr(9) + "Layout");
    //             render_text(", 0, 1, &m_allGeneratedDS[");
    //             render_text(std::to_string(ds_index));
    //             render_text("], 0, nullptr);");

    //             render_text(kernel->decl->getNameAsString().substr(9) + "Cmd");
    //             render_text("(");
    //             for (size_t i = 0; i < expr->getNumArgs(); i++) {
    //                 render_expression(expr->getArg(i));
    //                 if (i < expr->getNumArgs() - 1)
    //                     render_text(", ");
    //             }
    //             render_text(")");
    //             render_text(";");
    //             render_text("vkCmdPipelineBarrier(m_currCmdBuffer,
    //             prevStageBits,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, "
    //                         "0, 1, &memoryBarrier, 0, nullptr, 0, nullptr);");
    //             render_text("prevStageBits = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;");
    //             render_text("}");

    //             break;
    //         }
    //     }
    //     if (!is_kernel_call) {
    //         Codegen::render_method_call(expr);
    //     }
    // }

    // void KernelCodegen::render_field_access(const MemberExpr* expr) {
    //     if (dyn_cast<CXXThisExpr>(expr->getBase())) {
    //         if (is_vector_specialization(expr->getMemberDecl()->getType())) {
    //             render_text(expr->getMemberDecl()->getNameAsString());
    //         } else {
    //             render_text("ubo[0].");
    //             render_text(expr->getMemberDecl()->getNameAsString());
    //         }
    //     } else {
    //         Codegen::render_field_access(expr);
    //     }
    // }

    // void KernelCodegen::render_method_call(const CXXMemberCallExpr* expr) {
    //     if (!dyn_cast<CXXThisExpr>(expr->getImplicitObjectArgument())) {
    //         render_text("ubo[0].");
    //         // note_found(expr->getExprLoc(), "here");
    //         // outs() << expr->getImplicitObjectArgument()->IgnoreParenImpCasts()->getStmtClassName() << "\n";
    //         // outs() << dyn_cast<MemberExpr>(expr->getImplicitObjectArgument()) << "\n";
    //         render_text(dyn_cast<MemberExpr>(expr->getImplicitObjectArgument()->IgnoreParenImpCasts())
    //                         ->getMemberDecl()
    //                         ->getNameAsString());
    //         render_text("_");
    //         render_text(expr->getMethodDecl()->getNameAsString());
    //     } else {
    //         Codegen::render_method_call(expr);
    //     }
    // }

} // namespace kslicer
