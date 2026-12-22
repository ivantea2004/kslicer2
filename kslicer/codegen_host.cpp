#include "kslicer/codegen_host.hpp"
#include "kslicer/codegen.hpp"
#include "kslicer/core/context.hpp"
#include "kslicer/utils.hpp"
#include "kslicer/utils/assert.hpp"
#include "kslicer/utils/compiler.hpp"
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

    std::string codegen_shader_source(const Context& ctx, const KernelFunctionInfo& kernel_function,
                                      const NDKernelInfo& info) {

        struct VarDeclInfo {

            VarDeclInfo(const VarDecl* decl) {
                type = render_type_name(decl->getType());
                name = decl->getNameAsString();
            }

            std::string type;
            std::string name;
        };

        KernelCodegen codegen;

        for (auto i : info.used_structs) {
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

        for (auto field : ctx.all_used_regular_fields) {
            codegen.buffer += "    ";
            codegen.render_type(field->getType());
            codegen.buffer += " ";
            codegen.buffer += field->getNameAsString();
            if (field->getType()->isArrayType()) {
                codegen.buffer += "[" + std::to_string(get_type_array_size(field->getType())) + "]";
            }
            codegen.buffer += ";\n";
        }

        for (auto i : ctx.all_used_buffer_fields) {
            codegen.buffer += "    uint " + i->getNameAsString() + "_size;\n";
            codegen.buffer += "    uint " + i->getNameAsString() + "_capacity;\n";
        }

        codegen.buffer += "    uint dummy_last;\n";
        codegen.buffer += "};\n";

        for (auto binding : info.used_buffer_args) {
            QualType t = binding->getType();
            QualType u = t->isPointerType() ? t->getPointeeType() : get_vector_specialization_type(t);
            codegen.buffer += "RWStructuredBuffer<" + render_type_name(u) + ", ScalarDataLayout> " +
                              binding->getNameAsString() + ";\n";
        }
        for (auto binding : info.used_buffer_fields) {
            QualType t = binding->getType();
            QualType u = t->isPointerType() ? t->getPointeeType() : get_vector_specialization_type(t);
            codegen.buffer += "RWStructuredBuffer<" + render_type_name(u) + ", ScalarDataLayout> " +
                              binding->getNameAsString() + ";\n";
        }
        codegen.buffer += "StructuredBuffer<UBO, ScalarDataLayout> ubo;\n";

        codegen.buffer += R"(                
float4   operator*(float4x4 m, float4 v) { return mul(m,v); }
float3   operator*(float4x4 m, float3 v) { return mul(m, float4(v,1.0f)).xyz; }
float3   operator*(float3x3 m, float3 v) { return mul(m,v); }
)";

        for (auto i : info.used_constants) {
            codegen.buffer += "static const " + render_type_name(i->getType()) + " " + i->getNameAsString();
            if (i->getType()->isArrayType()) {
                codegen.buffer += "[" + std::to_string(get_type_array_size(i->getType())) + "]";
            }
            codegen.buffer += " = ";
            codegen.render_expression(i->getInit());
            codegen.buffer += ";\n";
        }

        for (auto i : info.used_functions) {
            codegen.render_function(i);
        }

        codegen.buffer += "struct KernelArgs\n{\n";

        for (size_t i = 0; i < kernel_function.decl->getNumParams(); ++i) {
            auto p = kernel_function.decl->getParamDecl(i);
            auto [type, name] = VarDeclInfo(p);
            if (info.is_regular_arg(p)) {
                codegen.buffer += "    " + type + " " + name + ";\n";
            }
        }

        for (auto i : info.bounds_args) {
            auto [type, name] = VarDeclInfo(i);
            codegen.buffer += "    uint " + name + ";\n";
        }

        if (info.bounds_args.size() < 2) {
            codegen.buffer += "    uint iNumElementsY;\n";
        }
        if (info.bounds_args.size() < 3) {
            codegen.buffer += "    uint iNumElementsZ;\n";
        }
        codegen.buffer += "    uint tFlagsMask;\n";

        codegen.buffer += "};\n";

        codegen.buffer += "[shader(\"compute\")]\n";

        codegen.buffer += "[numthreads(";
        codegen.buffer += std::to_string(info.get_work_group_size(0)) + ", ";
        codegen.buffer += std::to_string(info.get_work_group_size(1)) + ", ";
        codegen.buffer += std::to_string(info.get_work_group_size(2)) + ")]\n";
        codegen.buffer += "void main(uint3 a_globalTID: SV_DispatchThreadID, uint3 a_localTID : "
                          "SV_GroupThreadID, uniform KernelArgs kgenArgs)\n";

        codegen.buffer += "{\n";

        for (size_t i = 0; i < info.get_dimentions(); ++i) {
            auto [type, name] = VarDeclInfo(info.index_vars[i]);
            codegen.buffer += "    uint " + name + " = uint(a_globalTID[" + std::to_string(i) + "]);\n";
        }

        for (size_t i = 0; i < kernel_function.decl->getNumParams(); ++i) {
            auto p = kernel_function.decl->getParamDecl(i);
            auto [type, name] = VarDeclInfo(p);
            if (info.is_bound_arg(p) || info.is_regular_arg(p)) {
                codegen.buffer += "    " + type + " " + name + " = kgenArgs." + name + ";\n";
            }
        }

        codegen.buffer += "    if (";

        for (size_t i = 0; i < info.get_dimentions(); ++i) {
            auto index_var = VarDeclInfo(info.index_vars[i]);
            auto bound_var = VarDeclInfo(info.bounds_args[i]);
            codegen.buffer += index_var.name + " < " + bound_var.name;
            if (i + 1 < info.get_dimentions()) {
                codegen.buffer += " && ";
            }
        }

        codegen.buffer += ")\n";
        codegen.render_statement(info.body, 1);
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

    bool codegen(std::filesystem::path kslicer_directory, const Config& config, const Context& ctx) {
        json data = json::object();

        /* -------------------------------------------------------------------------- */
        /*                                   Kernels                                  */
        /* -------------------------------------------------------------------------- */

        std::string build_cmds = "";

        data["KernelsDecls"] = json::array();
        data["Kernels"] = json::array();

        auto find_kernel_with_name = [&](std::string name) -> nlohmann::json& {
            for (auto& i : data["Kernels"]) {
                if (i["Name"] == name) {
                    return i;
                }
            }
            KSLICER_ASSERT(false);
        };

        auto add_kernel = [&](const KernelFunctionInfo& kernel_function, const NDKernelInfo& info) {
            auto kernel = json::object();
            kernel["Name"] = info.name;
            kernel["OriginalName"] = info.full_name;
            kernel["IsMega"] = false;
            kernel["IsGraphics"] = false;
            kernel["UseRayGen"] = false;
            kernel["FinishRed"] = false;
            kernel["HasLoopInit"] = false;
            kernel["HasLoopFinish"] = false;
            kernel["IsIndirect"] = false;

            kernel["Decl"] = info.name + "Cmd(" + args_decls_pack(kernel_function.decl) + ")";
            data["KernelsDecls"].push_back("virtual " + render_type_name(kernel_function.decl->getReturnType()) + " " +
                                           info.name + "Cmd(" + args_decls_pack(kernel_function.decl) + ");");

            kernel["WGSizeX"] = info.get_work_group_size(0);
            kernel["WGSizeY"] = info.get_work_group_size(1);
            kernel["WGSizeZ"] = info.get_work_group_size(2);

            kernel["AuxArgs"] = json::array();
            for (size_t i = 0; i < kernel_function.decl->getNumParams(); ++i) {
                auto p = kernel_function.decl->getParamDecl(i);
                if (info.is_regular_arg(p)) {
                    auto arg = json::object();
                    arg["Name"] = p->getNameAsString();
                    arg["Type"] = render_type_name(p->getType());
                    kernel["AuxArgs"].push_back(arg);
                }
            }

            kernel["SmplX"] = true;
            kernel["SmplY"] = true;
            kernel["SmplZ"] = true;
            kernel["tidX"] = info.get_dimentions() > 0 ? info.bounds_args[0]->getNameAsString() : "1";
            kernel["tidY"] = info.get_dimentions() > 1 ? info.bounds_args[1]->getNameAsString() : "1";
            kernel["tidZ"] = info.get_dimentions() > 2 ? info.bounds_args[2]->getNameAsString() : "1";
            kernel["EnableBlockExpansion"] = false;
            kernel["IsRTV"] = false;

            {
                auto shader_source = codegen_shader_source(ctx, kernel_function, info);

                std::filesystem::create_directories(config.shaders_directory);
                (void)write_entire_text_file(config.shaders_directory / (info.full_name + ".slang"), shader_source);
                build_cmds +=
                    "slangc " + info.full_name + ".slang -o " + info.full_name + ".comp.spv -warnings-disable 39001\n";
            }

            data["Kernels"].push_back(kernel);
        };

        for (const KernelFunctionInfo& i : ctx.kernels) {
            KSLICER_ASSERT(i.loops.size() == 1);
            add_kernel(i, i.loops[0]);
        }
#ifdef _WIN32
        std::string script_file_name = "build_slang.bat";
#else
        std::string script_file_name = "build_slang.sh";
#endif
        (void)write_entire_text_file(config.shaders_directory / script_file_name, build_cmds);

        /* -------------------------------------------------------------------------- */
        /*                              Control functions                             */
        /* -------------------------------------------------------------------------- */

        data["DescriptorSetsAll"] = json::array();

        size_t descriptors_count = 0;
        size_t descriptor_sets_count = 0;

        // size_t ds_id = 0;
        data["MainFunctions"] = json::array();
        for (auto control_function : ctx.control_functions) {
            auto decl = control_function.decl;
            std::string name = decl->getNameAsString();
            auto out = json::object();
            out["IsRTV"] = false;
            out["IsMega"] = false;
            out["LocalVarsBuffersDecl"] = {};
            out["Name"] = name;
            out["ReturnType"] = render_type_name(decl->getReturnType());

            out["DeclOrig"] = name + "(" + args_decls_pack(decl) + ")";
            out["Decl"] = name + "Cmd(VkCommandBuffer a_commandBuffer, " + args_decls_pack(decl) + ")";
            out["MainFuncDeclCmd"] = out["Decl"];
            out["OverrideMe"] = true;

            out["MainFuncTextCmd"] = control_function.body;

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

            out["FullImpl"]["ArgsOnSetInOut"] = in_out_args_pack + " 0";
            out["FullImpl"]["HasImages"] = false;

            out["DescriptorSets"] = json::array();

            for (size_t i = control_function.kernel_calls_begin; i < control_function.kernel_calls_end; ++i) {
                const KernelCallInfo& call = ctx.kernel_calls[i];
                auto& kernel = find_kernel_with_name(call.kernel_name);

                auto ds = json::object();
                ds["Id"] = descriptor_sets_count++;
                ds["KernelName"] = "UNNAMED_KERNEL";
                ds["ArgNames"] = "UNNAMED_ARGS";
                ds["IsServiceCall"] = false;
                ds["IsVirtual"] = false;
                ds["Layout"] = call.kernel_name + "DSLayout";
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
                ds["ArgNumber"] = index;

                kernel["Args"] = ds["Args"];
                kernel["ArgCount"] = ds["ArgNumber"];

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

        // size_t curr_ubo_offset = 0;
        data["UBO"] = json::object();
        data["UBO"]["UBOStructFields"] = json::array();
        for (auto i : ctx.all_used_regular_fields) {

            auto type = i->getType().getCanonicalType().getUnqualifiedType();
            std::string s;
            llvm::raw_string_ostream out(s);
            type.print(out, {{}});

            // const size_t host_align =
            // get_compiler_instance().getASTContext().getTypeAlignInChars(type).getQuantity(); const size_t host_size =
            // get_compiler_instance().getASTContext().getTypeSizeInChars(type).getQuantity(); const size_t device_align
            // = get_type_alignment(type);

            // KSLICER_ASSERT(host_size % 4 == 0);
            // KSLICER_ASSERT(host_align <= device_align && host_align <= host_size);

            // while (curr_ubo_offset % device_align != 0) {
            //     curr_ubo_offset += 4;
            //     auto padding = json::object();
            //     padding["Name"] = "padding_at_" + std::to_string(curr_ubo_offset);
            //     padding["Type"] = "uint32_t";
            //     padding["IsArray"] = false;
            //     padding["ArraySize"] = 0;
            //     padding["IsBool"] = false;
            //     padding["IsDummy"] = true;
            //     data["UBO"]["UBOStructFields"].push_back(padding);
            // }

            // curr_ubo_offset += host_size;

            auto field = json::object();
            field["Name"] = i->getNameAsString();
            field["Type"] = type->getAsRecordDecl() ? s : render_type_name(i->getType());
            field["IsArray"] = get_type_array_size(i->getType()) > 0;
            field["ArraySize"] = get_type_array_size(i->getType());
            field["IsBool"] = false;
            field["IsDummy"] = false;
            data["UBO"]["UBOStructFields"].push_back(field);
        }
        for (auto i : ctx.all_used_buffer_fields) {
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
        for (auto i : ctx.all_used_regular_fields) {
            auto var = json::object();
            var["IsArray"] = i->getType()->isArrayType();
            var["HasPrefix"] = false;
            var["IsConst"] = i->getType().getCanonicalType().getQualifiers().hasConst();
            var["Name"] = i->getNameAsString();
            data["ClassVars"].push_back(var);
        }

        /* -------------------------------------------------------------------------- */
        /*                                Vector fields                               */
        /* -------------------------------------------------------------------------- */

        data["ClassVectorVars"] = json::array();
        for (auto i : ctx.all_used_buffer_fields) {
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
        for (auto i : ctx.all_used_buffer_fields) {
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
        data["IncludeClassDecl"] = config.class_name + config.lowercase_suffix + ".h";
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
        data["ShaderFolder"] = "./shaders" + config.lowercase_suffix + "/";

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
            header_path = std::filesystem::relative(header_path, config.output_directory);
            data["MainInclude"] = header_path;
        }
        data["GenGpuApi"] = false;
        data["AdditionalIncludes"] = json::array();

        data["ClassDecls"] = json::array();

        data["SettersDecl"] = json::array();
        data["HasNameFunc"] = ctx.has_name_method;
        data["SetterFuncs"] = json::array();
        data["UpdateVectorFun"] = json::array();
        data["HasPrefixData"] = false;
        data["HasCommitDeviceFunc"] = true;
        data["HasCommitAppendedFunc"] = false;
        data["HasGetTimeFunc"] = true;
        data["UpdateMembersPlainData"] = ctx.has_update_members_plain_data_method;
        data["UpdateMembersVectorData"] = ctx.has_update_members_vector_data_method;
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
        std::string file_name = config.class_name + config.lowercase_suffix;

        if (!render_template(data, templates_directory / "vk_class.h", config.output_directory / (file_name + ".h")))
            return false;
        if (!render_template(data, templates_directory / "vk_class.cpp",
                             config.output_directory / (file_name + ".cpp")))
            return false;
        if (!render_template(data, templates_directory / "vk_class_init.cpp",
                             config.output_directory / (file_name + "_init.cpp")))
            return false;
        if (!render_template(data, templates_directory / "vk_class_ds.cpp",
                             config.output_directory / (file_name + "_ds.cpp")))
            return false;
        return true;
    }

} // namespace kslicer
