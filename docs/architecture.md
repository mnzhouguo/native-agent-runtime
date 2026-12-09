# Native Agent Runtime Core Architecture

第一版聚焦 Agent 执行闭环：Context → Model Client → Tool Registry/Executor → Final Response。

## Targets

- `agent_core`：Agent Loop、Context、Tools、Bash ProcessRunner（仅 C++ 标准库 + 平台进程 API）
- `agent_transport_curl`：HTTP 传输（libcurl）
- `agent_provider_openai`：OpenAI Compatible 协议（nlohmann/json）
- `agent_runtime`：C ABI 共享库（Windows DLL / 其他平台 so），供 Flutter FFI
- `agent_tests`：业务验收测试
- `agent_example`：组装示例

## 类图

```mermaid
classDiagram
    direction TB

    class Agent {
        -ModelClient* model_
        -ToolRegistry* tools_
        -AgentConfig config_
        -Context context_
        +run(user_input) Result~string~
        +context() Context
    }

    class AgentConfig {
        +string system_prompt
        +size_t max_steps
        +string model
    }

    class Context {
        -vector~Message~ messages_
        +add(Message)
        +add_tool_result(ToolResult)
        +messages() vector~Message~
        +clear()
    }

    class Message {
        +MessageRole role
        +string content
        +vector~ToolCall~ tool_calls
        +string tool_call_id
        +string name
    }

    class ToolCall {
        +string id
        +string name
        +string arguments
    }

    class ToolResult {
        +string tool_call_id
        +string name
        +string content
        +bool is_error
    }

    class Tool {
        +ToolSpec spec
        +handler(arguments_json) Result~string~
    }

    class ToolSpec {
        +string name
        +string description
        +string parameters_json
    }

    class ToolRegistry {
        -map~string,Tool~ tools_
        +register_tool(Tool) Result~void~
        +find(name) Tool*
        +specs() vector~ToolSpec~
    }

    class ToolExecutor {
        -ToolRegistry* registry_
        +execute(ToolCall) ToolResult
        +execute_all(calls) vector~ToolResult~
    }

    class ModelClient {
        <<abstract>>
        +complete(ModelRequest)* Result~ModelResponse~
    }

    class OpenAiClient {
        -HttpTransport* transport_
        -string base_url_
        -string api_key_
        -string model_
        +complete(ModelRequest) Result~ModelResponse~
    }

    class HttpTransport {
        <<abstract>>
        +post_json(url, headers, body)* Result~HttpResponse~
    }

    class ModelRequest {
        +string model
        +vector~Message~ messages
        +vector~ToolSpec~ tools
    }

    class ModelResponse {
        +string content
        +vector~ToolCall~ tool_calls
        +has_tool_calls() bool
    }

    class ProcessRunner {
        -string bash_path_
        +run(command, cwd, timeout) Result~ProcessOutput~
    }

    Agent --> ModelClient : model_
    Agent --> ToolRegistry : tools_
    Agent *-- AgentConfig : config_
    Agent *-- Context : context_
    Context o-- Message : messages_
    Message o-- ToolCall : tool_calls
    ToolRegistry o-- Tool : tools_
    Tool *-- ToolSpec : spec
    ToolExecutor --> ToolRegistry : registry_
    ToolExecutor ..> ToolCall : execute
    ToolExecutor ..> ToolResult : 产出
    Context ..> ToolResult : add_tool_result
    ModelClient <|-- OpenAiClient
    OpenAiClient --> HttpTransport : transport_
    ModelClient ..> ModelRequest : 入参
    ModelClient ..> ModelResponse : 出参
    Tool ..> ProcessRunner : bash handler 内部使用
    Agent ..> ToolExecutor : run 内创建
```

关系说明：

| 关系 | 含义 |
|------|------|
| `Agent → ModelClient / ToolRegistry` | 非拥有指针，生命周期由调用方保证 |
| `Agent *-- Context / AgentConfig` | Agent 内嵌持有 |
| `ToolRegistry o-- Tool` | 注册表拥有工具实例（按 name 索引） |
| `ToolExecutor → ToolRegistry` | 只读引用注册表，按名查找并调 `handler` |
| `OpenAiClient <|-- ModelClient` | 协议实现；经 `HttpTransport` 发 HTTP |
| `make_bash_tool` | 工厂函数，生成带 `ProcessRunner` 的 `Tool`（非类） |

## 整体架构

```mermaid
flowchart TB
    Caller["调用方<br/>examples / FFI / 测试"]
    Registry["ToolRegistry<br/>name → Tool{spec, handler}"]
    Agent["Agent<br/>持有 model_ / tools_ / context_"]
    Model["ModelClient<br/>OpenAI Compatible"]
    Loop["Agent::run<br/>agent_loop.cpp"]
    Executor["ToolExecutor<br/>按 tool_calls 查表执行"]
    Bash["bash handler<br/>ProcessRunner"]

    Caller -->|"register_tool"| Registry
    Caller -->|"构造 Agent(model, registry)"| Agent
    Agent --> Loop
    Loop -->|"complete(messages + specs)"| Model
    Loop -->|"有 tool_calls"| Executor
    Executor -->|"find(name)"| Registry
    Registry -->|"handler(args)"| Bash
    Executor -->|"add_tool_result"| Loop
    Loop -->|"无 tool_calls → 最终文本"| Caller
```

要点：

- **工具不会自动出现**；调用方先 `register_tool`，再把 `ToolRegistry` 交给 `Agent`。
- **Agent 只保存指针**，不负责注册；`run()` 里用 `ToolExecutor` 按名字执行。
- **模型只看到 `spec`**（名字/描述/参数 schema）；真正干活的是 `handler`。

## 工具注册逻辑

一个工具是「说明 + 回调」：

| 字段 | 作用 |
|------|------|
| `Tool.spec` | 发给模型：能调什么、参数长什么样 |
| `Tool.handler` | 本地执行：收到 JSON 参数，返回字符串结果 |

注册入口：`ToolRegistry::register_tool`。

```mermaid
flowchart LR
    Make["make_bash_tool / 手写 Tool"] --> Reg["register_tool(tool)"]
    Reg --> Check{"校验：name 非空<br/>handler 非空<br/>同名未注册"}
    Check -->|失败| Err["Result::err"]
    Check -->|成功| Map["tools_[name] = Tool"]
    Map --> Specs["specs() → 给模型"]
    Map --> Find["find(name) → 给执行器"]
```

典型调用顺序（创建 Agent 之前）：

```cpp
ToolRegistry registry;
registry.register_tool(make_bash_tool(ProcessRunner{}, cwd));
Agent agent(model, registry, config);
```

`agent_loop` **不注册工具**；它只在循环里 `tools_->specs()` 和 `ToolExecutor(*tools_)`。

## Agent 主循环

实现：`src/core/agent_loop.cpp` 的 `Agent::run`。

```mermaid
flowchart TD
    Start["run(user_input)"] --> Clear["context_.clear()"]
    Clear --> Init["可选 System + User 消息"]
    Init --> Exec["创建 ToolExecutor(*tools_)"]
    Exec --> Step{"step < max_steps?"}
    Step -->|否| Fail["err: exceeded max_steps"]
    Step -->|是| Req["组装 ModelRequest<br/>messages + tools_->specs()"]
    Req --> Complete["model_->complete"]
    Complete -->|失败| ModelErr["返回模型错误"]
    Complete -->|成功| AddAsst["context 追加 Assistant<br/>含 tool_calls"]
    AddAsst --> HasTools{"有 tool_calls?"}
    HasTools -->|否| Done["ok: 返回 content"]
    HasTools -->|是| RunTools["executor.execute_all"]
    RunTools --> WriteBack["context_.add_tool_result"]
    WriteBack --> Step
```

逐步含义：

1. **清空上下文**：每次 `run` 独立，避免跨次污染。
2. **ToolExecutor**：构造时绑定已有 `ToolRegistry`，不拷贝工具表。
3. **调模型**：带上历史消息和工具 `specs`。
4. **无 tool_calls**：模型给最终答复，直接返回。
5. **有 tool_calls**：`execute_all` → `find(name)` → 调 `handler` → 结果写回 Context，进入下一步。
6. **步数耗尽**：返回错误，防止死循环。

## 执行器与注册表的关系

```mermaid
sequenceDiagram
    participant Loop as Agent::run
    participant Model as ModelClient
    participant Exec as ToolExecutor
    participant Reg as ToolRegistry
    participant H as Tool.handler

    Loop->>Model: complete(messages, specs)
    Model-->>Loop: tool_calls[{name, arguments}]
    Loop->>Exec: execute_all(tool_calls)
    loop 每个 ToolCall
        Exec->>Reg: find(name)
        Reg-->>Exec: Tool*
        Exec->>H: handler(arguments_json)
        H-->>Exec: Result content
    end
    Exec-->>Loop: vector ToolResult
    Loop->>Loop: add_tool_result → 下一轮 complete
```

## Loop（摘要）

1. 写入用户消息  
2. 调用模型  
3. 若有 Tool Call：顺序执行工具，写回 Tool Result，继续循环  
4. 否则返回最终文本  

V0.2 增加 `bash` 工具：模型生成 Bash 命令，由 ProcessRunner 真实执行，用于 Markdown 等文件读写编辑；不内置 Markdown 解析引擎。验收测试走真实模型 API，并在临时目录中编辑知识库 Markdown 副本。

暂不包含 Memory、RAG、MCP、多 Agent、动态插件。
