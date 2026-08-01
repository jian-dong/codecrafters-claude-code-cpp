#include "tool_runtime.h"

#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {

void Check(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

std::string TextOf(const mcp::CallToolResult& result) {
    Check(result.content.size() == 1, "expected one content block");
    Check(result.content.front().type == "text", "expected text content");
    return result.content.front().text;
}

class TemporaryDirectory {
public:
    TemporaryDirectory() {
        const auto suffix = std::chrono::steady_clock::now().time_since_epoch().count();
        path_ = std::filesystem::temp_directory_path() / ("tool-runtime-test-" + std::to_string(suffix));
        std::filesystem::create_directories(path_);
    }

    ~TemporaryDirectory() {
        std::error_code ignored;
        std::filesystem::remove_all(path_, ignored);
    }

    const std::filesystem::path& path() const {
        return path_;
    }

private:
    std::filesystem::path path_;
};

void CatalogIsFixedAndMcpShaped() {
    const mcp::ToolRuntime runtime;
    const auto tools = runtime.ListTools();

    Check(tools.size() == 3, "expected three tools");
    Check(tools[0].name == "Read", "Read must be first");
    Check(tools[1].name == "Write", "Write must be second");
    Check(tools[2].name == "Bash", "Bash must be third");

    for (const auto& tool : tools) {
        Check(tool.input_schema.at("type") == "object", "tool schema must accept an object");
        Check(
            tool.input_schema.at("$schema") == "http://json-schema.org/draft-07/schema#",
            "tool schema must declare Draft-07"
        );
        Check(tool.input_schema.at("additionalProperties") == false, "unexpected arguments must be rejected");
    }
}

void RequestAndArgumentErrorsFollowTheMcpSplit() {
    const mcp::ToolRuntime runtime;

    const auto unknown = runtime.Call("Missing", mcp::Json::object());
    Check(!unknown.has_value(), "unknown tool must fail at the protocol seam");
    Check(unknown.error().code == -32602, "unknown tool must use invalid params");

    const auto non_object_arguments = runtime.Call("Read", mcp::Json::array());
    Check(!non_object_arguments.has_value(), "non-object arguments must fail at the protocol seam");
    Check(non_object_arguments.error().code == -32602, "malformed arguments must use invalid params");

    const auto missing_argument = runtime.Call("Read", mcp::Json::object());
    Check(missing_argument.has_value(), "known-tool validation failure must produce a Tool Result");
    Check(missing_argument->is_error, "missing argument must set isError");

    const auto wrong_type = runtime.Call("Bash", {{"command", 42}});
    Check(wrong_type.has_value(), "known-tool type failure must produce a Tool Result");
    Check(wrong_type->is_error, "wrong argument type must set isError");
}

void ReadAndWriteAreObservableThroughTheInterface() {
    TemporaryDirectory temporary;
    const mcp::ToolRuntime runtime;
    const auto file = temporary.path() / "note.txt";

    const auto write = runtime.Call("Write", {{"file_path", file.string()}, {"content", "hello"}});
    Check(write.has_value(), "valid Write must produce a Tool Result");
    Check(!write->is_error, "successful Write must not be an error");

    const auto read = runtime.Call("Read", {{"file_path", file.string()}});
    Check(read.has_value(), "valid Read must produce a Tool Result");
    Check(!read->is_error, "successful Read must not be an error");
    Check(TextOf(*read) == "hello", "Read must return the written bytes");

    const auto missing = runtime.Call("Read", {{"file_path", (temporary.path() / "missing").string()}});
    Check(missing.has_value(), "missing file is an execution result, not a protocol error");
    Check(missing->is_error, "missing file must set isError");
}

void BashReportsSuccessAndFailureAsToolResults() {
    const mcp::ToolRuntime runtime;

    const auto success = runtime.Call("Bash", {{"command", "printf tool-runtime-ok"}});
    Check(success.has_value(), "valid Bash call must produce a Tool Result");
    Check(!success->is_error, "zero exit must not be an error");
    Check(TextOf(*success) == "tool-runtime-ok", "Bash must capture output");

    const auto failure = runtime.Call("Bash", {{"command", "printf failed-output; exit 7"}});
    Check(failure.has_value(), "non-zero exit is an execution result, not a protocol error");
    Check(failure->is_error, "non-zero exit must set isError");
    Check(TextOf(*failure).find("exit code 7") != std::string::npos, "Bash result must include exit code");
    Check(TextOf(*failure).find("failed-output") != std::string::npos, "Bash result must retain output");
}

} // namespace

int main() {
    try {
        CatalogIsFixedAndMcpShaped();
        RequestAndArgumentErrorsFollowTheMcpSplit();
        ReadAndWriteAreObservableThroughTheInterface();
        BashReportsSuccessAndFailureAsToolResults();
    } catch (const std::exception& error) {
        std::cerr << "tool-runtime test failed: " << error.what() << '\n';
        return 1;
    }

    std::cout << "tool-runtime tests passed\n";
    return 0;
}
