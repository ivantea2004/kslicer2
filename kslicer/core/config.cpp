#include "kslicer/core/config.hpp"
#include "kslicer/core/command_line.hpp"
#include "kslicer/utils/diagnostics.hpp"
#include "kslicer/utils/io.hpp"
#define JSON_DIAGNOSTIC_POSITIONS 1
#include <nlohmann/json.hpp>
namespace kslicer {
    using namespace nlohmann;

    json get_required_value(std::optional<json> desired_value, const json& object, std::string key) {
        if (desired_value.has_value()) {
            return desired_value.value();
        }
        return object.at(key);
    }
    json get_required_value(std::optional<json> desired_value, const json& object, std::string key,
                            json default_value) {
        if (desired_value.has_value()) {
            return desired_value.value();
        }
        if (object.contains(key)) {
            return object.at(key);
        }
        return default_value;
    }

    template <typename T>
    std::optional<T> get_optional_value(const std::optional<T>& desired_value, const json& object, std::string key) {
        if (desired_value.has_value()) {
            return desired_value.value();
        }
        if (object.contains(key)) {
            return object.at(key);
        }
        return std::nullopt;
    }

    Config::Config(const CommandLine& command_line) {
        if (auto scope = read_entire_text_file(command_line.config_path)) {
            try {

                auto validate_known_keys = [&](const json& object, std::initializer_list<const char*> known_keys) {
                    for (auto i = object.begin(); i != object.end(); ++i) {
                        bool ok = false;
                        for (auto key : known_keys) {
                            if (i.key() == key) {
                                ok = true;
                                break;
                            }
                        }
                        if (!ok) {
                            diagnostic(Error("unknown key '%0'"), scope, object.at(i.key()).start_pos()) << i.key();
                        }
                    }
                };

                auto expect_value_if_contains = [&](const json& object, std::string key, std::string expected_value) {
                    if (object.contains(key)) {
                        std::string value = object.at(key);
                        if (value != expected_value) {
                            diagnostic(Error("expected \"%0\" to have value \"%1\""), scope, object.at(key).start_pos())
                                << key << expected_value;
                        }
                    }
                };

                const json config = json::parse(scope.data(), nullptr, true, /* ignore_comments */ true);
                const json options = config.at("options");

                validate_known_keys(config, {"mainClass", "baseDirectory", "source", "includeProcess", "includeIgnore",
                                             "defines", "options", "end"});

                validate_known_keys(options,
                                    {"-shaderCC", "-shaderFolderPrefix", "-suffix", "-new_rawname", "-expand_macro",
                                     "-reorderLoops", "-composInterface", "-composImplementation"});

                expect_value_if_contains(config, "end", "");
                expect_value_if_contains(options, "end", "");
                expect_value_if_contains(options, "-expand_macro", "1");
                (void)options.at("-new_rawname");
                expect_value_if_contains(options, "-new_rawname", "1");

                class_name = config.at("mainClass");
                composition_interface =
                    get_optional_value(command_line.composition_interface, options, "-composInterface");
                composition_implementation =
                    get_optional_value(command_line.composition_implementation, options, "-composImplementation");
                mega_kernel = get_required_value(command_line.mega_kernel, options, "-megakernel", false);
                shader_compiler = get_required_value(command_line.shader_compiler, options, "-shaderCC");

                suffix = get_required_value(std::nullopt, options, "-suffix", "_Generated");
                for (char c : suffix) {
                    lowercase_suffix.push_back(std::tolower(c));
                }

                shaders_directory_prefix = get_required_value(std::nullopt, options, "-shaderFolderPrefix", "");

                const std::filesystem::path config_directory = command_line.config_path.parent_path();
                const std::filesystem::path base_directory =
                    config_directory / get_required_value(std::nullopt, config, "baseDirectory", ".");
                shaders_directory =
                    (base_directory / (shaders_directory_prefix + "shaders" + lowercase_suffix)).lexically_normal();

                const json sources = config.at("source");
                if (sources.size() == 0) {
                    diagnostic(Error("at least one source file is required"), scope, sources.start_pos());
                } else {
                    compiler_args.source = (base_directory / sources[0]).lexically_normal();
                    output_directory = compiler_args.source.parent_path();
                    for (size_t i = 1; i < sources.size(); ++i) {
                        compiler_args.forced_includes.push_back((base_directory / sources[i]).lexically_normal());
                    }
                }
                const json defines = get_required_value(std::nullopt, config, "defines", json::object());
                for (auto i : defines.items()) {
                    compiler_args.defines.push_back({i.key(), i.value()});
                }

                for (auto i : config.at("includeProcess")) {
                    compiler_args.include_directories.push_back((base_directory / i).lexically_normal());
                }
                for (auto i : config.at("includeIgnore")) {
                    compiler_args.include_directories.push_back((base_directory / i).lexically_normal());
                }
                compiler_args.include_directories.push_back(
                    (command_line.kslicer_directory / "TINYSTL").lexically_normal());

            } catch (const json::exception& e) {

                std::string m = e.what();
                const size_t pos1 = m.find("] (bytes ");
                const size_t pos2 = m.find(") ");
                if (pos1 == std::string::npos || pos2 == std::string::npos) {
                    // Somehow exception does not have expected pattern
                    diagnostic(Error("%0"), scope, 0) << m;
                } else {
                    const size_t location_pos = pos1 + 9;
                    const size_t message_pos = pos2 + 2;
                    size_t location = 0;

                    for (size_t i = location_pos; i < m.length() && std::isdigit(m[i]); ++i) {
                        location *= 10;
                        location += m[i] - '0';
                    }

                    diagnostic(Error("%0"), scope, location) << m.substr(message_pos);
                }
            }
        }
    }

} // namespace kslicer
