#include "kslicer/codegen_host.hpp"
#include "kslicer/codegen.hpp"
#include "kslicer/core/context.hpp"
#include "kslicer/utils.hpp"
#include "kslicer/utils/assert.hpp"
#include "kslicer/utils/compiler_instance.hpp"
#include "kslicer/utils/diagnostics.hpp"
#include "kslicer/utils/io.hpp"
#include "kslicer/utils/match.hpp"
#include "kslicer/utils/template_rendering.hpp"
#include <clang/AST/AST.h>
#include <clang/AST/Attr.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Frontend/CompilerInstance.h>
#include <nlohmann/json.hpp>

namespace kslicer {
    using namespace nlohmann;
    using llvm::outs;

    struct VarDeclInfo {

        VarDeclInfo(const VarDecl* decl) {
            type = render_type_name(decl->getType());
            name = decl->getNameAsString();
        }

        std::string type;
        std::string name;
    };

    // std::string get_size_annotation(const ParmVarDecl* p) {
    //     std::string size_value;
    //     for (const AnnotateAttr* attr : p->specific_attrs<AnnotateAttr>()) {
    //         if (attr->getAnnotation() == StringRef{"kslicer::size"}) {
    //             KSLICER_ASSERT(attr->args_size() == 1);
    //             const StringLiteral* value = dyn_cast<StringLiteral>(*attr->args_begin());
    //             KSLICER_ASSERT(value);
    //             std::string text = string_from_source_range(value->getSourceRange());
    //             return text.substr(1, text.length() - 2);
    //         }
    //     }

    //     diagnostic(Error("missing size annotation"), p->getLocation());
    //     return "MISSING";
    // }

    std::string codegen_shader_source(const Context& context, const KernelFunctionInfo& info) {
        KSLICER_ASSERT(info.loops.size() == 1);
        const NDKernelInfo& loop = info.loops[0];

        KernelCodegen codegen;

        for (auto i : loop.used_structs) {
            codegen.buffer += "struct " + i->getNameAsString() + "\n{\n";
            for (auto field : i->fields()) {
                codegen.buffer += "    ";
                codegen.render_type(field->getType());
                codegen.buffer += " ";
                codegen.buffer += field->getNameAsString();
                if (field->getType()->isArrayType()) {
                    codegen.buffer += "[" + std::to_string(get_type_array_size(field->getType())) + "]";
                }
                codegen.buffer += ";\n";
            }
            codegen.buffer += "};\n";
        }

        codegen.buffer += "struct UBO\n{\n";

        for (auto i : loop.used_regular_fields) {
            codegen.buffer += "    ";
            codegen.render_type(i->getType());
            codegen.buffer += " ";
            codegen.buffer += i->getNameAsString();
            codegen.buffer += ";\n";
        }

        for (auto i : loop.used_buffer_fields) {
            codegen.buffer += "    uint " + i->getNameAsString() + "_size;\n";
            codegen.buffer += "    uint " + i->getNameAsString() + "_capacity;\n";
        }

        codegen.buffer += "    uint dummy_last;\n";
        codegen.buffer += "};\n";

        for (auto binding : loop.used_buffer_fields) {
            QualType t = binding->getType();
            QualType u = t->isPointerType() ? t->getPointeeType() : get_vector_specialization_type(t);
            codegen.buffer += "RWStructuredBuffer<" + render_type_name(u) + "> " + binding->getNameAsString() + ";\n";
        }
        for (auto binding : loop.used_buffer_args) {
            QualType t = binding->getType();
            QualType u = t->isPointerType() ? t->getPointeeType() : get_vector_specialization_type(t);
            codegen.buffer += "RWStructuredBuffer<" + render_type_name(u) + "> " + binding->getNameAsString() + ";\n";
        }
        codegen.buffer += "StructuredBuffer<UBO> ubo;\n";

        codegen.buffer += R"(                
float4   operator*(float4x4 m, float4 v) { return mul(m,v); }
float3   operator*(float4x4 m, float3 v) { return mul(m, float4(v,1.0f)).xyz; }
float3   operator*(float3x3 m, float3 v) { return mul(m,v); }
)";

        for (auto i : loop.used_constants) {
            codegen.buffer += "static const " + render_type_name(i->getType()) + " " + i->getNameAsString();
            if (i->getType()->isArrayType()) {
                codegen.buffer += "[" + std::to_string(get_type_array_size(i->getType())) + "]";
            }
            codegen.buffer += " = ";
            codegen.render_expression(i->getInit());
            codegen.buffer += ";\n";
        }

        for (auto i : loop.used_functions) {
            codegen.render_function(i);
        }

        codegen.buffer += "struct KernelArgs\n{\n";

        for (size_t i = 0; i < info.decl->getNumParams(); ++i) {
            auto p = info.decl->getParamDecl(i);
            auto [type, name] = VarDeclInfo(p);
            if (loop.is_regular_arg(p)) {
                codegen.buffer += "    " + type + " " + name + ";\n";
            }
        }

        for (auto i : loop.bounds_args) {
            auto [type, name] = VarDeclInfo(i);
            codegen.buffer += "    uint " + name + ";\n";
        }

        if (loop.bounds_args.size() < 2) {
            codegen.buffer += "    uint iNumElementsY;\n";
        }
        if (loop.bounds_args.size() < 3) {
            codegen.buffer += "    uint iNumElementsZ;\n";
        }
        codegen.buffer += "    uint tFlagsMask;\n";

        codegen.buffer += "};\n";

        codegen.buffer += "[shader(\"compute\")]\n";

        codegen.buffer += "[numthreads(";
        codegen.buffer += std::to_string(loop.get_work_group_size(0)) + ", ";
        codegen.buffer += std::to_string(loop.get_work_group_size(1)) + ", ";
        codegen.buffer += std::to_string(loop.get_work_group_size(2)) + ")]\n";
        codegen.buffer += "void main(uint3 a_globalTID: SV_DispatchThreadID, uint3 a_localTID : "
                          "SV_GroupThreadID, uniform KernelArgs kgenArgs)\n";

        codegen.buffer += "{\n";

        for (size_t i = 0; i < loop.get_dimentions(); ++i) {
            auto [type, name] = VarDeclInfo(loop.index_vars[i]);
            codegen.buffer += "    uint " + name + " = uint(a_globalTID[" + std::to_string(i) + "]);\n";
        }

        for (size_t i = 0; i < info.decl->getNumParams(); ++i) {
            auto p = info.decl->getParamDecl(i);
            auto [type, name] = VarDeclInfo(p);
            if (loop.is_bound_arg(p) || loop.is_regular_arg(p)) {
                codegen.buffer += "    " + type + " " + name + " = kgenArgs." + name + ";\n";
            }
        }

        codegen.buffer += "    if (";

        for (size_t i = 0; i < loop.get_dimentions(); ++i) {
            auto index_var = VarDeclInfo(loop.index_vars[i]);
            auto bound_var = VarDeclInfo(loop.bounds_args[i]);
            codegen.buffer += index_var.name + " < " + bound_var.name;
            if (i + 1 < loop.get_dimentions()) {
                codegen.buffer += " && ";
            }
        }

        codegen.buffer += ")\n";
        codegen.render_statement(loop.body, 1);
        codegen.buffer += "}\n";

        return codegen.buffer;
    }

    std::string args_pack(const FunctionDecl* decl) {
        std::string out;
        for (size_t i = 0; i < decl->getNumParams(); ++i) {
            out += decl->getParamDecl(i)->getNameAsString();
            out += i + 1 < decl->getNumParams() ? ", " : "";
        }
        return out;
    }

    std::string args_decls_pack(const FunctionDecl* decl) {
        std::string out;
        for (size_t i = 0; i < decl->getNumParams(); ++i) {
            auto p = decl->getParamDecl(i);
            out += render_type_name(p->getType()) + " " + p->getNameAsString();
            out += i + 1 < decl->getNumParams() ? ", " : "";
        }
        return out;
    }

    bool codegen(std::filesystem::path kslicer_directory, const Config& config, const Context& info) {

        auto class_directory = config.sources[0].parent_path();

        json data = json::object();

        /* -------------------------------------------------------------------------- */
        /*                                   Kernels                                  */
        /* -------------------------------------------------------------------------- */

        std::string build_cmds = "";

        data["KernelsDecls"] = json::array();
        data["Kernels"] = json::array();
        for (const KernelFunctionInfo& i : info.kernels) {
            auto kernel = json::object();
            std::string name = i.decl->getNameAsString().substr(9);
            kernel["Name"] = name;
            kernel["OriginalName"] = i.decl->getNameAsString();
            kernel["IsMega"] = false;
            kernel["IsGraphics"] = false;
            kernel["UseRayGen"] = false;
            kernel["FinishRed"] = false;
            kernel["HasLoopInit"] = false;
            kernel["HasLoopFinish"] = false;
            kernel["IsIndirect"] = false;

            KSLICER_ASSERT(i.loops.size() == 1);
            const NDKernelInfo& loop = i.loops[0];

            kernel["Decl"] = name + "Cmd(" + args_decls_pack(i.decl) + ")";
            data["KernelsDecls"].push_back("virtual " + render_type_name(i.decl->getReturnType()) + " " + name +
                                           "Cmd(" + args_decls_pack(i.decl) + ");");

            // {
            //     std::string decl;
            //     decl += i.decl->getNameAsString().substr(9) + "Cmd";
            //     decl += "(";
            //     for (size_t j = 0; j < i.decl->getNumParams(); j++) {
            //         decl += render_type_name(i.decl->getParamDecl(j)->getType());
            //         decl += " ";
            //         decl += i.decl->getParamDecl(j)->getNameAsString();
            //         if (j < i.decl->getNumParams() - 1)
            //             decl += ", ";
            //     }
            //     decl += ")";
            //     kernel["Decl"] = decl;
            // }

            kernel["WGSizeX"] = loop.get_work_group_size(0);
            kernel["WGSizeY"] = loop.get_work_group_size(1);
            kernel["WGSizeZ"] = loop.get_work_group_size(2);

            kernel["AuxArgs"] = json::array();
            for (size_t j = 0; j < i.decl->getNumParams(); j++) {
                auto p = i.decl->getParamDecl(j);
                auto [type, name] = VarDeclInfo(p);
                if (loop.is_regular_arg(p)) {
                    auto arg = json::object();
                    arg["Name"] = name;
                    arg["Type"] = type;
                    kernel["AuxArgs"].push_back(arg);
                }
            }

            kernel["SmplX"] = true;
            kernel["SmplY"] = true;
            kernel["SmplZ"] = true;
            kernel["tidX"] = loop.get_dimentions() > 0 ? loop.bounds_args[0]->getNameAsString() : "1";
            kernel["tidY"] = loop.get_dimentions() > 1 ? loop.bounds_args[1]->getNameAsString() : "1";
            kernel["tidZ"] = loop.get_dimentions() > 2 ? loop.bounds_args[2]->getNameAsString() : "1";
            kernel["EnableBlockExpansion"] = false;

            // auto args = json::array();
            // for (auto binding : loop.used_buffer_fields) {
            //     auto arg = json::object();
            //     arg["Name"] = "m_vdata" + binding->getNameAsString();
            //     arg["Id"] = args.size();
            //     arg["Type"] = "VK_DESCRIPTOR_TYPE_STORAGE_BUFFER";
            //     arg["IsTextureArray"] = false;
            //     arg["Count"] = 1;
            //     args.push_back(arg);
            // }
            // for (auto binding : loop.used_buffer_args) {
            //     auto arg = json::object();
            //     arg["Name"] = "m_vdata" + binding->getNameAsString();
            //     arg["Id"] = args.size();
            //     arg["Type"] = "VK_DESCRIPTOR_TYPE_STORAGE_BUFFER";
            //     arg["IsTextureArray"] = false;
            //     arg["Count"] = 1;
            //     args.push_back(arg);
            // }
            // kernel["Args"] = args;
            // kernel["ArgCount"] = args.size();
            kernel["IsRTV"] = false;

            {
                auto shader_source = codegen_shader_source(info, i);

                std::filesystem::create_directories(config.shaders_directory);
                (void)write_entire_text_file(config.shaders_directory / (i.decl->getNameAsString() + ".slang"),
                                             shader_source);
                build_cmds += "slangc " + (i.decl->getNameAsString() + ".slang") + " -o " +
                              (i.decl->getNameAsString() + ".comp") + ".spv" + " -warnings-disable 39001\n";
            }

            data["Kernels"].push_back(kernel);
        }
        (void)write_entire_text_file(config.shaders_directory / "build_slang.bat", build_cmds);

        // data["KernelsDecls"] = json::array();
        // for (const KernelFunctionInfo& i : info.kernels) {
        //     std::string decl;
        //     decl += "virtual ";
        //     decl += render_type_name(i.decl->getReturnType());
        //     decl += " ";
        //     decl += i.decl->getNameAsString().substr(9) + "Cmd";
        //     decl += "(";
        //     for (size_t j = 0; j < i.decl->getNumParams(); j++) {
        //         decl += render_type_name(i.decl->getParamDecl(j)->getType());
        //         decl += " ";
        //         decl += i.decl->getParamDecl(j)->getNameAsString();
        //         if (j < i.decl->getNumParams() - 1)
        //             decl += ", ";
        //     }
        //     decl += ");";
        //     data["KernelsDecls"].push_back(decl);
        // }

        /* -------------------------------------------------------------------------- */
        /*                              Control functions                             */
        /* -------------------------------------------------------------------------- */

        data["DescriptorSetsAll"] = json::array();

        size_t descriptors_count = 0;
        size_t descriptor_sets_count = 0;

        // size_t ds_id = 0;
        data["MainFunctions"] = json::array();
        for (auto control_function : info.control_functions) {
            auto decl = control_function.decl;
            std::string name = decl->getNameAsString();
            auto out = json::object();
            out["IsRTV"] = false;
            out["IsMega"] = false;
            out["LocalVarsBuffersDecl"] = {};
            out["Name"] = name;
            out["ReturnType"] = render_type_name(decl->getReturnType());

            // std::string args_sequence;
            // std::string args_decls_sequence;

            // for (size_t i = 0; i < decl->getNumParams(); ++i) {
            //     auto p = decl->getParamDecl(i);
            //     auto [type, name] = VarDeclInfo(p);

            //     args_decls_sequence += type + " " + name;
            //     args_decls_sequence += i + 1 < decl->getNumParams() ? ", " : "";

            //     args_sequence += name;
            //     args_sequence += i + 1 < decl->getNumParams() ? ", " : "";
            // }

            // out["InOutVars"] = json::array();
            // for (size_t i = 0; i < decl->getNumParams(); ++i) {
            //     auto p = decl->getParamDecl(i);
            //     if (p->getType()->isPointerType()) {
            //         auto in_out_var = json::object();
            //         in_out_var["IsTexture"] = false;
            //         in_out_var["Name"] = p->getNameAsString();
            //         out["InOutVars"].push_back(in_out_var);
            //     }
            // }

            out["DeclOrig"] = name + "(" + args_decls_pack(decl) + ")";
            out["Decl"] = name + "Cmd(VkCommandBuffer a_commandBuffer, " + args_decls_pack(decl) + ")";
            out["MainFuncDeclCmd"] = out["Decl"];
            out["OverrideMe"] = true;

            ControlFunctionCodegen codegen(info, decl, descriptor_sets_count);
            codegen.render_statement(decl->getBody(), 0);
            out["MainFuncTextCmd"] = codegen.buffer;

            out["FullImpl"] = json::object();
            out["FullImpl"]["ArgsOnCall"] = args_pack(decl);
            out["FullImpl"]["InputData"] = json::array();
            out["FullImpl"]["OutputData"] = json::array();
            out["InOutVars"] = json::array();

            std::string in_out_args_pack;
            for (auto i : control_function.in_out_vars) {
                auto var = json::object();
                var["IsTexture"] = false;
                var["Name"] = i->getNameAsString();
                var["DataSize"] = control_function.get_size(i);
                var["DataType"] = render_type_name(i->getType()->getPointeeType());
                in_out_args_pack += i->getNameAsString() + "GPU" + ", 0, ";
                out["InOutVars"].push_back(var);
                if (control_function.is_input(i)) {
                    out["FullImpl"]["InputData"].push_back(var);
                } else {
                    out["FullImpl"]["OutputData"].push_back(var);
                }
            }
            // for (size_t i = 0; i < decl->getNumParams(); ++i) {
            //     auto p = decl->getParamDecl(i);
            //     if (p->getType()->isPointerType()) {
            //         auto size_value = get_size_annotation(p);
            //         auto var = json::object();
            //         var["IsTexture"] = false;
            //         var["Name"] = p->getNameAsString();
            //         var["DataSize"] = size_value;
            //         var["DataType"] = render_type_name(p->getType()->getPointeeType());
            //         in_out_args_sequence += p->getNameAsString() + "GPU" + ", 0, ";

            //         if (p->getType()->getPointeeType().hasQualifiers()) {
            //             out["FullImpl"]["InputData"].push_back(var);
            //         } else {
            //             out["FullImpl"]["OutputData"].push_back(var);
            //         }
            //     }
            // }
            out["FullImpl"]["ArgsOnSetInOut"] = in_out_args_pack + " 0";
            out["FullImpl"]["HasImages"] = false;

            out["DescriptorSets"] = json::array();

            for (const KernelCallInfo& call : control_function.kernel_calls) {
                const KernelFunctionInfo* kernel = info.get_kernel(call.expr->getMethodDecl());
                // KSLICER_ASSERT(kernel->loops.size() == 1);
                // const NDKernelInfo& loop = kernel->loops[0];
                auto ds = json::object();
                ds["Id"] = descriptor_sets_count++;
                // ds["KernelName"] = kernel->decl->getNameAsString();
                // ds["ArgNames"] = "ARG_NAMES()";
                ds["KernelName"] = "UNNAMED_KERNEL";
                ds["ArgNames"] = "UNNAMED_ARGS";
                ds["IsServiceCall"] = false;
                ds["IsVirtual"] = false;
                // ds["ArgNumber"] = kernel->bindings.size();
                ds["Layout"] = kernel->decl->getNameAsString().substr(9) + "DSLayout";
                ds["Args"] = json::array();

                size_t index = 0;

                auto add_buffer = [&](std::string name) {
                    auto arg = json::object();
                    arg["IsTexture"] = false;
                    arg["IsTextureArray"] = false;
                    arg["IsAccelStruct"] = false;
                    arg["Type"] = "VK_DESCRIPTOR_TYPE_STORAGE_BUFFER";
                    arg["Count"] = 1;
                    arg["Id"] = index++;
                    arg["Name"] = name;
                    descriptors_count++;
                    ds["Args"].push_back(arg);
                };

                for (auto i : call.bindings) {
                    if (i.kind == BindingKind::IN_OUT) {
                        add_buffer(control_function.decl->getNameAsString() + "_local." + i.decl->getNameAsString());
                    } else if (i.kind == BindingKind::FIELD) {
                        add_buffer("m_vdata." + i.decl->getNameAsString());
                    } else {
                        KSLICER_ASSERT(false);
                    }
                }

                // for (size_t j = 0; j < call_expr.expr->getNumArgs(); j++) {
                //     auto arg = call_expr.expr->getArg(j)->IgnoreParenImpCasts();
                //     if (auto [buffer, method] = match_this_vector_member_method_call(arg); buffer && method) {
                //         if (method->getNameAsString() == "data") {
                //             add_buffer("m_vdata." + buffer->getNameAsString());
                //         } else {
                //             diagnostic(Error("expected .data()"), arg->getExprLoc());
                //         }
                //     } else if (auto ref = dyn_cast<DeclRefExpr>(arg)) {
                //         if (auto p = dyn_cast<ParmVarDecl>(ref->getDecl())) {
                //             if (p->getType()->isPointerType()) {
                //                 add_buffer(control_function.decl->getNameAsString() + "_local." +
                //                 p->getNameAsString());
                //             }
                //         }
                //     }
                // }

                // for (auto binding : loop.used_buffer_fields) {
                //     // if (binding.is_implicit()) {
                //     add_buffer("m_vdata." + binding->getNameAsString());
                //     // }
                //     // if (!dyn_cast<FieldDecl>(binding)) {
                //     //     continue;
                //     // }
                //     // add_buffer("m_vdata." + binding->getNameAsString());
                // }
                ds["ArgNumber"] = index;
                for (auto& i : data["Kernels"]) {
                    if (i["OriginalName"] == kernel->decl->getNameAsString()) {
                        i["Args"] = ds["Args"];
                        i["ArgCount"] = ds["ArgNumber"];
                    }
                }

                data["DescriptorSetsAll"].push_back(ds);
                out["DescriptorSets"].push_back(ds);
            }

            data["MainFunctions"].push_back(out);
        }
        data["TotalBuffersUsed"] = descriptors_count;
        data["TotalDSNumber"] = descriptor_sets_count;

        /* -------------------------------------------------------------------------- */
        /*                               Uniform fields                               */
        /* -------------------------------------------------------------------------- */

        data["UBO"] = json::object();
        data["UBO"]["UBOStructFields"] = json::array();
        for (auto i : info.all_used_regular_fields) {
            auto field = json::object();
            field["Name"] = i->getNameAsString();
            field["Type"] = render_type_name(i->getType());
            field["IsArray"] = get_type_array_size(i->getType()) > 0;
            field["ArraySize"] = get_type_array_size(i->getType());
            field["IsBool"] = false;
            field["IsDummy"] = false;
            data["UBO"]["UBOStructFields"].push_back(field);
        }
        for (auto i : info.all_used_buffer_fields) {
            auto field = json::object();
            field["Name"] = i->getNameAsString() + "_size";
            field["Type"] = "uint";
            field["IsArray"] = false;
            field["ArraySize"] = 0;
            field["IsBool"] = false;
            field["IsDummy"] = false;
            data["UBO"]["UBOStructFields"].push_back(field);
            field["Name"] = i->getNameAsString() + "_capacity";
            data["UBO"]["UBOStructFields"].push_back(field);
        }

        data["ClassVars"] = json::array();
        for (auto i : info.all_used_regular_fields) {
            auto var = json::object();
            var["IsArray"] = i->getType()->isArrayType();
            var["HasPrefix"] = false;
            var["IsConst"] = false;
            var["Name"] = i->getNameAsString();
            data["ClassVars"].push_back(var);
        }

        /* -------------------------------------------------------------------------- */
        /*                                Vector fields                               */
        /* -------------------------------------------------------------------------- */

        data["ClassVectorVars"] = json::array();
        for (auto i : info.all_used_buffer_fields) {
            auto buffer = json::object();
            buffer["Name"] = i->getNameAsString();
            buffer["IsVFHBuffer"] = false;
            buffer["VFHLevel"] = 0;
            buffer["AccessSymb"] = ".";
            buffer["WithBuffRef"] = false;
            buffer["TypeOfData"] = render_type_name(get_vector_specialization_type(i->getType()));
            buffer["IsHashMap"] = false;
            buffer["IsNNWeights"] = false;
            buffer["IsNNLayers"] = false;
            data["ClassVectorVars"].push_back(buffer);
        }

        data["VectorMembers"] = json::array();
        for (auto i : info.all_used_buffer_fields) {
            auto buffer = json::object();
            buffer["Name"] = i->getNameAsString();
            buffer["IsVFHBuffer"] = false;
            buffer["VFHLevel"] = 0;
            buffer["HasPrefix"] = false;
            buffer["IsHashMap"] = false;
            data["VectorMembers"].push_back(buffer);
        }

        data["UseServiceScan"] = false;
        data["UseServiceSort"] = false;
        data["HasAllRefs"] = false;
        data["UseRayGen"] = false;
        data["IncludeClassDecl"] = config.class_name + config.suffix + ".h";
        data["SceneMembers"] = json::array();
        data["ForceProxy"] = false;
        data["IntersectionHierarhcy"] = json::object();
        data["IntersectionHierarhcy"]["Implementations"] = json::array();
        data["HasIntersectionShaders"] = false;
        data["Constructors"] = json::array();
        {
            auto ctor = json::object();
            ctor["NumParams"] = 0;
            ctor["ClassName"] = config.class_name;
            data["Constructors"].push_back(ctor);
        }

        data["MainClassName"] = config.class_name;
        data["MainClassSuffix"] = config.suffix;

        data["SlangShaders"] = true;
        data["UseVulkan11"] = false;

        data["SpecConstants"] = json::array();

        data["ShaderSingleFile"] = "";

        data["EnableTimeStamps"] = false;

        data["HaveLocalContainers"] = false;

        data["UseSubGroups"] = false;

        data["HasFullImpl"] = true;

        data["RemapTables"] = json::array();

        data["UseSeparateUBO"] = false;

        data["TexArrayMembers"] = json::array();

        data["ClassTextureVars"] = json::array();
        data["ClassTexArrayVars"] = json::array();
        data["SamplerMembers"] = json::array();
        data["RedVectorVars"] = json::array(); // ???
        data["IndirectDispatches"] = json::array();

        data["MultipleSourceShaders"] = true;
        data["ShaderFolder"] = "./shaders" + config.suffix + "/";

        data["UsePipelineCache"] = false;
        data["UseSpecConstWgSize"] = false;
        data["Hierarchies"] = json::array();
        data["UseServiceMemCopy"] = false;
        data["UseMatMult"] = false;
        data["IsMega"] = false;
        data["IsRTV"] = false;
        data["UniformUBO"] = false;
        data["ContantUBO"] = true;
        data["ISV2"] = json::array();
        data["TextureMembers"] = json::array();
        data["GlobalUseInt64"] = false;
        data["GlobalUseFloat64"] = false;
        data["GlobalUseInt16"] = false;
        data["HasRTXAccelStruct"] = false;
        data["ForceRayGen"] = false;
        data["UseCallable"] = false;
        data["HasIntersectionShaders"] = false;
        data["HasVarPointers"] = false;
        data["HasTextureArray"] = false;
        data["GlobalUseDoubleAtomics"] = false;
        data["GlobalUseFloatAtomics"] = false;
        data["GlobalUseHalf"] = false;
        data["GlobalUseInt8"] = false;
        data["GlobalUse8BitStorage"] = false;
        data["GlobalUse16BitStorage"] = false;

        data["TotalTexArrayUsed"] = 0;
        data["TotalTexCombinedUsed"] = 0;
        data["TotalTexStorageUsed"] = 0;
        data["TotalAccels"] = 0;

        {
            auto class_decl = find_global_declaration(config.class_name);
            auto loc = class_decl->getLocation();
            auto& c = get_compiler_instance();
            auto& s = c.getSourceManager();
            std::string name = s.getBufferName(loc).str();

            std::filesystem::path header_path = name;
            header_path = std::filesystem::relative(header_path, class_directory);
            data["MainInclude"] = header_path;
        }
        data["GenGpuApi"] = false;
        data["AdditionalIncludes"] = json::array();

        data["ClassDecls"] = json::array();

        data["SettersDecl"] = json::array();
        data["HasNameFunc"] = true;
        data["SetterFuncs"] = json::array();
        data["UpdateVectorFun"] = json::array();
        data["HasPrefixData"] = false;
        data["HasCommitDeviceFunc"] = true;
        data["HasGetTimeFunc"] = true;
        data["UpdateMembersPlainData"] = true;
        data["UpdateMembersVectorData"] = true;
        data["UpdateMembersTextureData"] = false;
        data["HasGetResDirFunc"] = false;
        data["ShaderFolderPrefix"] = config.shaders_directory_prefix;
        data["PlainMembersUpdateFunctions"] = "";
        data["VectorMembersUpdateFunctions"] = "";
        data["SetterVars"] = json::array();
        data["DefineGetTempBufferSize"] = false;
        data["GenerateSceneRestrictions"] = true;

        data["HasHashMaps"] = false;
        data["HashMapSubgroups"] = false;
        data["HasGraphics"] = false;
        data["GPDynamicRendering"] = false;
        data["HasGPIndirect"] = false;
        data["GlobalUseCoopMat"] = false;

        data["NNWeights"] = json::array();
        data["GlobalUseCoopVec"] = false;
        data["GlobalUseScalarLayout"] = false;

        std::filesystem::path templates_directory = kslicer_directory / "templates";
        std::string file_name = config.class_name + config.suffix;

        if (!render_template(data, templates_directory / "vk_class.h", class_directory / (file_name + ".h")))
            return false;
        if (!render_template(data, templates_directory / "vk_class.cpp", class_directory / (file_name + ".cpp")))
            return false;
        if (!render_template(data, templates_directory / "vk_class_init.cpp",
                             class_directory / (file_name + "_init.cpp")))
            return false;
        if (!render_template(data, templates_directory / "vk_class_ds.cpp", class_directory / (file_name + "_ds.cpp")))
            return false;
        return true;
    }

} // namespace kslicer
