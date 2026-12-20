#include "kslicer/core/config.hpp"
#include "kslicer/utils/diagnostics.hpp"
#include "kslicer/utils/io.hpp"
#define JSON_DIAGNOSTIC_POSITIONS 1
#include <nlohmann/json.hpp>
namespace kslicer {

    bool Config::from_file(std::filesystem::path config_path) {
        using namespace nlohmann;

        if (auto scope = read_entire_text_file(config_path)) {
            try {

                auto validate_known_keys = [&](const json& j, std::initializer_list<const char*> known_keys) {
                    for (auto i = j.begin(); i != j.end(); ++i) {
                        bool ok = false;
                        for (auto key : known_keys) {
                            if (i.key() == key) {
                                ok = true;
                                break;
                            }
                        }
                        if (!ok) {
                            auto value = j.at(i.key());
                            diagnostic(Warning("unknown key '%0'"), scope, value.start_pos()) << i.key();
                        }
                    }
                };

                static auto at_if_contains = [](const json& object, std::string key,
                                                const json& default_value) -> const json& {
                    return object.contains(key) ? object.at(key) : default_value;
                };

                const json config = nlohmann::json::parse(scope.data(), nullptr, true, /* ignore_comments */ true);
                const json options = config.at("options");

                validate_known_keys(
                    config, {"mainClass", "baseDirectory", "source", "includeProcess", "includeIgnore", "options"});

                validate_known_keys(options, {"-shaderCC", "-shaderFolderPrefix", "-suffix"});

                class_name = config.at("mainClass");
                suffix = at_if_contains(options, "-suffix", "_Generated");
                lowercase_suffix = suffix;
                for (char& c : lowercase_suffix) {
                    c = std::tolower(c);
                }

                shaders_directory_prefix = at_if_contains(options, "-shaderFolderPrefix", "");
                shader_compiler = at_if_contains(options, "-shaderCC", "slang");

                std::filesystem::path config_directory = config_path.parent_path();
                std::filesystem::path base_directory = config_directory / at_if_contains(config, "baseDirectory", ".");
                std::vector<std::filesystem::path> source = config.at("source");
                std::vector<std::filesystem::path> include_process = config.at("includeProcess");
                std::vector<std::filesystem::path> include_ignore = config.at("includeIgnore");

                for (auto i : source) {
                    sources.push_back((base_directory / i).lexically_normal());
                }
                for (auto i : include_process) {
                    include_directories.push_back((base_directory / i).lexically_normal());
                }
                for (auto i : include_ignore) {
                    include_directories.push_back((base_directory / i).lexically_normal());
                }

                shaders_directory =
                    (base_directory / (shaders_directory_prefix + "shaders" + lowercase_suffix)).lexically_normal();

                return true;
            } catch (const nlohmann::json::exception& e) {

                std::string m = e.what();
                const size_t pos1 = m.find("] (bytes ");
                const size_t pos2 = m.find(") ");
                if (pos1 == std::string::npos || pos2 == std::string::npos) {
                    // Somehow exception does not have expected pattern
                    diagnostic(Error("%0"), scope, 0) << m;
                    return false;
                }
                const size_t location_pos = pos1 + 9;
                const size_t message_pos = pos2 + 2;
                size_t location = 0;

                for (size_t i = location_pos; i < m.length() && std::isdigit(m[i]); ++i) {
                    location *= 10;
                    location += m[i] - '0';
                }

                diagnostic(Error("%0"), scope, location) << m.substr(message_pos);
                return false;
            }
        } else {
            return false;
        }
    }

    void Config::dump() const {

        llvm::outs() << "class_name: " << class_name << "\n";
        llvm::outs() << "suffix: " << suffix << "\n";
        llvm::outs() << "lowercase_suffix: " << lowercase_suffix << "\n";
        llvm::outs() << "shaders_directory_prefix: " << shaders_directory_prefix << "\n";
        llvm::outs() << "shader_compiler: " << shader_compiler << "\n";
        for (size_t i = 0; i < sources.size(); ++i) {
            llvm::outs() << "sources[" << i << "]: " << sources[i] << "\n";
        }
        for (size_t i = 0; i < include_directories.size(); ++i) {
            llvm::outs() << "include_directories[" << i << "]: " << include_directories[i] << "\n";
        }
        llvm::outs() << "shaders_directory: " << shaders_directory << "\n";
    }

} // namespace kslicer
