#include "tool_runtime.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <fstream>
#include <functional>
#include <sstream>
#include <utility>

#include <nlohmann/json-schema.hpp>
#include <sys/wait.h>

namespace mcp {
namespace {

constexpr int kInvalidParams = -32602;
constexpr int kInternalError = -32603;

using Handler = std::function<CallToolResult(const Json&)>;

struct Entry {
    Tool tool;
    Handler execute;
};

CallToolResult TextResult(std::string text, bool is_error = false) {
    return CallToolResult{
        .content = {{.type = "text", .text = std::move(text)}},
        .structured_content = std::nullopt,
        .is_error = is_error,
    };
}

CallToolResult ReadFile(const Json& arguments) {
    const std::string file_path = arguments.at("file_path").get<std::string>();
    std::ifstream file(file_path, std::ios::binary);

    if (!file) {
        return TextResult("Unable to read file: " + file_path, true);
    }

    std::ostringstream contents;
    contents << file.rdbuf();
    return TextResult(contents.str());
}

CallToolResult WriteFile(const Json& arguments) {
    const std::string file_path = arguments.at("file_path").get<std::string>();
    const std::string content = arguments.at("content").get<std::string>();
    std::ofstream file(file_path, std::ios::binary | std::ios::trunc);

    if (!file) {
        return TextResult("Unable to write file: " + file_path, true);
    }

    file.write(content.data(), static_cast<std::streamsize>(content.size()));
    file.close();

    if (!file) {
        return TextResult("Unable to write file: " + file_path, true);
    }

    return TextResult("Successfully wrote file: " + file_path);
}

CallToolResult RunCommand(const Json& arguments) {
    const std::string command = arguments.at("command").get<std::string>();
    FILE* pipe = popen((command + " 2>&1").c_str(), "r");

    if (pipe == nullptr) {
        return TextResult("Failed to start command", true);
    }

    std::string output;
    std::array<char, 4096> buffer{};
    std::size_t bytes_read;

    while ((bytes_read = std::fread(buffer.data(), 1, buffer.size(), pipe)) > 0) {
        output.append(buffer.data(), bytes_read);
    }

    const int status = pclose(pipe);
    if (status == -1) {
        return TextResult("Failed to obtain command status\n" + output, true);
    }

    if (!WIFEXITED(status)) {
        return TextResult("Command terminated without an exit code\n" + output, true);
    }

    if (WEXITSTATUS(status) != 0) {
        return TextResult(
            "Command failed with exit code " + std::to_string(WEXITSTATUS(status)) + "\n" + output,
            true
        );
    }

    return TextResult(std::move(output));
}

Json ObjectSchema(Json properties, Json required) {
    return {
        {"$schema", "http://json-schema.org/draft-07/schema#"},
        {"type", "object"},
        {"properties", std::move(properties)},
        {"required", std::move(required)},
        {"additionalProperties", false},
    };
}

const std::vector<Entry>& Entries() {
    static const std::vector<Entry> kCatalog = {
        {
            .tool = {
                .name = "Read",
                .description = "Read and return the contents of a file",
                .input_schema = ObjectSchema(
                    {{"file_path", {{"type", "string"}, {"description", "The path to the file to read"}}}},
                    Json::array({"file_path"})
                ),
                .annotations = {
                    {"readOnlyHint", true},
                    {"destructiveHint", false},
                    {"idempotentHint", true},
                },
            },
            .execute = ReadFile,
        },
        {
            .tool = {
                .name = "Write",
                .description = "Write content to a file",
                .input_schema = ObjectSchema(
                    {
                        {"file_path", {{"type", "string"}, {"description", "The path of the file to write to"}}},
                        {"content", {{"type", "string"}, {"description", "The content to write to the file"}}},
                    },
                    Json::array({"file_path", "content"})
                ),
                .annotations = {
                    {"readOnlyHint", false},
                    {"destructiveHint", true},
                    {"idempotentHint", true},
                },
            },
            .execute = WriteFile,
        },
        {
            .tool = {
                .name = "Bash",
                .description = "Execute a shell command",
                .input_schema = ObjectSchema(
                    {{"command", {{"type", "string"}, {"description", "The command to execute"}}}},
                    Json::array({"command"})
                ),
                .annotations = {
                    {"readOnlyHint", false},
                    {"destructiveHint", true},
                    {"idempotentHint", false},
                },
            },
            .execute = RunCommand,
        },
    };

    return kCatalog;
}

} // namespace

std::vector<Tool> ToolRuntime::ListTools() const {
    std::vector<Tool> tools;
    tools.reserve(Entries().size());

    for (const Entry& entry : Entries()) {
        tools.push_back(entry.tool);
    }

    return tools;
}

std::expected<CallToolResult, ProtocolError> ToolRuntime::Call(
    std::string_view name,
    const Json& arguments
) const {
    const auto entry = std::find_if(Entries().begin(), Entries().end(), [name](const Entry& candidate) {
        return candidate.tool.name == name;
    });

    if (entry == Entries().end()) {
        return std::unexpected(ProtocolError{
            .code = kInvalidParams,
            .message = "Unknown tool: " + std::string(name),
        });
    }

    if (!arguments.is_object()) {
        return std::unexpected(ProtocolError{
            .code = kInvalidParams,
            .message = "Tool arguments must be an object",
        });
    }

    try {
        nlohmann::json_schema::json_validator validator(entry->tool.input_schema);
        validator.validate(arguments);
    } catch (const std::exception& error) {
        return TextResult("Invalid arguments for " + entry->tool.name + ": " + error.what(), true);
    }

    try {
        return entry->execute(arguments);
    } catch (const std::exception& error) {
        return std::unexpected(ProtocolError{
            .code = kInternalError,
            .message = "Tool runtime failure: " + std::string(error.what()),
        });
    }
}

} // namespace mcp
