#include "coding_assistant.h"

#include <cstdlib>
#include <iostream>
#include <string>

#include <cpr/cpr.h>
#include <nlohmann/json.hpp>

#include "tool_runtime.h"

namespace coding_assistant {
namespace {

using Json = nlohmann::json;

Json ToOpenRouterTools(const std::vector<mcp::Tool>& tools) {
    Json result = Json::array();

    for (const mcp::Tool& tool : tools) {
        result.push_back({
            {"type", "function"},
            {"function", {
                {"name", tool.name},
                {"description", tool.description},
                {"parameters", tool.input_schema},
            }},
        });
    }

    return result;
}

std::string ToOpenRouterContent(const mcp::CallToolResult& result) {
    std::string content;

    for (const mcp::ContentBlock& block : result.content) {
        if (!content.empty()) {
            content += '\n';
        }
        content += block.text;
    }

    if (result.is_error) {
        return "Tool error: " + content;
    }

    return content;
}

} // namespace

int Run(int argc, char* argv[]) {
    if (argc < 3 || std::string(argv[1]) != "-p") {
        std::cerr << "Expected first argument to be '-p'" << std::endl;
        return 1;
    }

    const std::string prompt = argv[2];
    if (prompt.empty()) {
        std::cerr << "Prompt must not be empty" << std::endl;
        return 1;
    }

    const char* api_key_env = std::getenv("OPENROUTER_API_KEY");
    const char* base_url_env = std::getenv("OPENROUTER_BASE_URL");
    const std::string api_key = api_key_env ? api_key_env : "";
    const std::string base_url = base_url_env ? base_url_env : "https://openrouter.ai/api/v1";

    if (api_key.empty()) {
        std::cerr << "OPENROUTER_API_KEY is not set" << std::endl;
        return 1;
    }

    Json messages = Json::array({
        {{"role", "user"}, {"content", prompt}}
    });

    const mcp::ToolRuntime tool_runtime;
    const Json tools = ToOpenRouterTools(tool_runtime.ListTools());

    std::cerr << "Logs from your program will appear here!" << std::endl;

    while (true) {
        const Json request_body = {
            {"model", "anthropic/claude-haiku-4.5"},
            {"messages", messages},
            {"tools", tools}
        };

        const cpr::Response response = cpr::Post(
            cpr::Url{base_url + "/chat/completions"},
            cpr::Header{
                {"Authorization", "Bearer " + api_key},
                {"Content-Type", "application/json"}
            },
            cpr::Body{request_body.dump()}
        );

        if (response.status_code != 200) {
            std::cerr << "HTTP error: " << response.status_code << std::endl;
            return 1;
        }

        const Json result = Json::parse(response.text);
        if (!result.contains("choices") || result["choices"].empty()) {
            std::cerr << "No choices in response" << std::endl;
            return 1;
        }

        const Json& message = result["choices"][0]["message"];
        messages.push_back(message);

        if (!message.contains("tool_calls") || message["tool_calls"].empty()) {
            std::cout << message["content"].get<std::string>();
            return 0;
        }

        for (const Json& tool_call : message["tool_calls"]) {
            std::string tool_result;

            try {
                const Json& function = tool_call.at("function");
                const std::string function_name = function.at("name").get<std::string>();
                const Json arguments = Json::parse(function.at("arguments").get<std::string>());
                const auto result = tool_runtime.Call(function_name, arguments);

                if (result) {
                    tool_result = ToOpenRouterContent(*result);
                } else {
                    tool_result = "Protocol error " + std::to_string(result.error().code) + ": "
                        + result.error().message;
                }
            } catch (const std::exception& error) {
                tool_result = "Protocol error -32602: Malformed tool call: " + std::string(error.what());
            }

            messages.push_back({
                {"role", "tool"},
                {"tool_call_id", tool_call["id"]},
                {"content", tool_result}
            });
        }
    }
}

} // namespace coding_assistant
