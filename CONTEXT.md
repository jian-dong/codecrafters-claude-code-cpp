# Coding Assistant

The coding assistant answers a Prompt by exchanging turns with a Model and using local Tools when requested.

## Language

**Prompt**:
The user's initial request that starts a coding session.
_Avoid_: Query, input

**Model**:
The external reasoning system that produces assistant turns and may request tool use.
_Avoid_: LLM provider, chat backend

**Tool**:
A local capability advertised to the Model and available during a coding session.
_Avoid_: Function, command

**Tool Call**:
A Model request to invoke one Tool with named arguments.
_Avoid_: Function call, tool invocation

**Tool Result**:
The MCP-compatible outcome returned to the Model after a valid Tool Call. It carries content plus an error status, including recoverable execution or argument failures that the Model can use to continue reasoning.
_Avoid_: Tool response, command output

**Protocol Error**:
An MCP-level rejection of a malformed request, an unknown Tool, or a failure that prevents the Tool Call from being processed as a valid call. It is distinct from a Tool Result whose execution ended in error.
_Avoid_: Tool failure, Tool Result error
