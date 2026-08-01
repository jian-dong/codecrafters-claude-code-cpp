#ifndef CODECRAFTERS_CLAUDE_CODE_CPP_INCLUDE_TOOL_RUNTIME_H_
#define CODECRAFTERS_CLAUDE_CODE_CPP_INCLUDE_TOOL_RUNTIME_H_

#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace mcp {

using Json = nlohmann::json;

struct Tool {
    std::string name;
    std::string description;
    Json input_schema;
    Json annotations;
};

struct ContentBlock {
    std::string type;
    std::string text;
};

struct CallToolResult {
    std::vector<ContentBlock> content;
    std::optional<Json> structured_content;
    bool is_error = false;
};

struct ProtocolError {
    int code;
    std::string message;
};

class ToolRuntime {
public:
    [[nodiscard]] std::vector<Tool> ListTools() const;

    [[nodiscard]] std::expected<CallToolResult, ProtocolError> Call(
        std::string_view name,
        const Json& arguments
    ) const;
};

} // namespace mcp

#endif  // CODECRAFTERS_CLAUDE_CODE_CPP_INCLUDE_TOOL_RUNTIME_H_
