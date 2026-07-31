#include <array>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include <cpr/cpr.h>
#include <nlohmann/json.hpp>
#include <sys/wait.h>

using json = nlohmann::json;

int main(int argc, char* argv[]) {
    if (argc < 3 || std::string(argv[1]) != "-p") {
        std::cerr << "Expected first argument to be '-p'" << std::endl;
        return 1;
    }

    std::string prompt = argv[2];

    if (prompt.empty()) {
        std::cerr << "Prompt must not be empty" << std::endl;
        return 1;
    }

    const char* api_key_env = std::getenv("OPENROUTER_API_KEY");
    const char* base_url_env = std::getenv("OPENROUTER_BASE_URL");

    std::string api_key = api_key_env ? api_key_env : "";
    std::string base_url = base_url_env ? base_url_env : "https://openrouter.ai/api/v1";

    if (api_key.empty()) {
        std::cerr << "OPENROUTER_API_KEY is not set" << std::endl;
        return 1;
    }

    json messages = json::array({
        {{"role", "user"}, {"content", prompt}}
    });

    const json tools = json::array({
        {
            {"type", "function"},
            {"function", {
                {"name", "Read"},
                {"description", "Read and return the contents of a file"},
                {"parameters", {
                    {"type", "object"},
                    {"properties", {
                        {"file_path", {
                            {"type", "string"},
                            {"description", "The path to the file to read"}
                        }}
                    }},
                    {"required", json::array({"file_path"})}
                }}
            }}
        },
        {
            {"type", "function"},
            {"function", {
                {"name", "Write"},
                {"description", "Write content to a file"},
                {"parameters", {
                    {"type", "object"},
                    {"required", json::array({"file_path", "content"})},
                    {"properties", {
                        {"file_path", {
                            {"type", "string"},
                            {"description", "The path of the file to write to"}
                        }},
                        {"content", {
                            {"type", "string"},
                            {"description", "The content to write to the file"}
                        }}
                    }}
                }}
            }}
        },
        {
            {"type", "function"},
            {"function", {
                {"name", "Bash"},
                {"description", "Execute a shell command"},
                {"parameters", {
                    {"type", "object"},
                    {"required", json::array({"command"})},
                    {"properties", {
                        {"command", {
                            {"type", "string"},
                            {"description", "The command to execute"}
                        }}
                    }}
                }}
            }}
        }
    });

    // You can use print statements as follows for debugging, they'll be visible when running tests.
    std::cerr << "Logs from your program will appear here!" << std::endl;

    while (true) {
        const json request_body = {
            {"model", "anthropic/claude-haiku-4.5"},
            {"messages", messages},
            {"tools", tools}
        };

        cpr::Response response = cpr::Post(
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

        json result = json::parse(response.text);

        if (!result.contains("choices") || result["choices"].empty()) {
            std::cerr << "No choices in response" << std::endl;
            return 1;
        }

        const json& message = result["choices"][0]["message"];
        messages.push_back(message);

        if (!message.contains("tool_calls") || message["tool_calls"].empty()) {
            std::cout << message["content"].get<std::string>();
            return 0;
        }

        for (const json& tool_call : message["tool_calls"]) {
            const json& function = tool_call["function"];
            const std::string function_name = function["name"].get<std::string>();
            const json arguments = json::parse(function["arguments"].get<std::string>());
            std::string tool_result;

            if (function_name == "Read") {
                const std::string file_path = arguments["file_path"].get<std::string>();
                std::ifstream file(file_path, std::ios::binary);

                if (!file) {
                    std::cerr << "Unable to read file: " << file_path << std::endl;
                    return 1;
                }

                std::ostringstream contents;
                contents << file.rdbuf();
                tool_result = contents.str();
            } else if (function_name == "Write") {
                const std::string file_path = arguments["file_path"].get<std::string>();
                const std::string content = arguments["content"].get<std::string>();
                std::ofstream file(file_path, std::ios::binary | std::ios::trunc);

                if (!file) {
                    std::cerr << "Unable to write file: " << file_path << std::endl;
                    return 1;
                }

                file.write(content.data(), static_cast<std::streamsize>(content.size()));
                file.close();

                if (!file) {
                    std::cerr << "Unable to write file: " << file_path << std::endl;
                    return 1;
                }

                tool_result = "Successfully wrote file: " + file_path;
            } else if (function_name == "Bash") {
                const std::string command = arguments["command"].get<std::string>();
                FILE* pipe = popen((command + " 2>&1").c_str(), "r");

                if (pipe == nullptr) {
                    tool_result = "Failed to start command";
                } else {
                    std::array<char, 4096> buffer{};
                    std::size_t bytes_read;

                    while ((bytes_read = std::fread(buffer.data(), 1, buffer.size(), pipe)) > 0) {
                        tool_result.append(buffer.data(), bytes_read);
                    }

                    const int status = pclose(pipe);
                    if (status == -1) {
                        tool_result = "Failed to obtain command status\n" + tool_result;
                    } else if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
                        const std::string exit_status = WIFEXITED(status)
                            ? std::to_string(WEXITSTATUS(status))
                            : "unknown";
                        tool_result = "Command failed with exit code " + exit_status + "\n" + tool_result;
                    }
                }
            } else {
                std::cerr << "Unsupported tool: " << function_name << std::endl;
                return 1;
            }

            messages.push_back({
                {"role", "tool"},
                {"tool_call_id", tool_call["id"]},
                {"content", tool_result}
            });
        }
    }
}
