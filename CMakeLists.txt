cmake_minimum_required(VERSION 3.13)

project(codecrafters-claude-code)

set(CMAKE_CXX_STANDARD 23) # Enable the C++23 standard

find_package(cpr CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(nlohmann_json_schema_validator CONFIG REQUIRED)

add_library(tool-runtime src/tool_runtime.cc)
target_include_directories(tool-runtime PUBLIC include)
target_link_libraries(
    tool-runtime
    PUBLIC nlohmann_json::nlohmann_json
    PRIVATE nlohmann_json_schema_validator::validator
)

add_executable(
    claude-code
    src/main.cc
    src/coding_assistant.cc
)
target_include_directories(claude-code PRIVATE include)
target_link_libraries(
    claude-code
    PRIVATE cpr::cpr nlohmann_json::nlohmann_json tool-runtime
)

include(CTest)
if(BUILD_TESTING)
    add_executable(tool-runtime-tests tests/tool_runtime_test.cc)
    target_link_libraries(tool-runtime-tests PRIVATE tool-runtime)
    add_test(NAME tool-runtime COMMAND tool-runtime-tests)
endif()
