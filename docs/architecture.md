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
        +run(user_input) Result~string~ 「Agent Loop」
        +context() Context
    }

    note for Agent "没有独立的 AgentLoop 类。\n主循环即 Agent::run，\n实现文件：src/core/agent_loop.cpp"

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
| **Agent Loop** | **不是单独的类**；就是 `Agent::run`，源码在 `agent_loop.cpp`（与 `agent.cpp` 拆文件实现） |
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

## 类协作时序图（主循环）

泳道只放协作对象；传输载体（`Message` / `ToolCall` 等）不单独占泳道。

```mermaid
sequenceDiagram
    participant Agent as Agent
    participant Ctx as Context
    participant Model as ModelClient
    participant Exec as ToolExecutor
    participant Registry as ToolRegistry

    loop step < max_steps
        Agent->>Ctx: 取 messages
        Agent->>Registry: 取 specs
        Agent->>Model: complete
        Model-->>Agent: 模型回复
        Agent->>Ctx: 写入 Assistant

        alt 无 tool_calls
            Agent-->>Agent: 返回最终文本
        else 有 tool_calls
            Agent->>Exec: execute_all
            Exec->>Registry: find + 调 handler
            Exec-->>Agent: 工具结果
            Agent->>Ctx: add_tool_result
        end
    end
```

## 会话 / 轮次 / 日志（DDD）

| 术语 | 含义 |
|------|------|
| **Session（会话）** | 长生命周期聚合根；可含多次用户消息；拥有 **Context** |
| **Turn（轮次）** | 一次 `Agent::run`：用户一条消息 → 整段 agent loop → 最终答复 |
| **Step** | Turn 内每一次 `complete`（及随后工具） |
| **Context** | 会话消息账本；跨 Turn 累加；可经 transcript 外化 |
| **transcript.json** | 可编辑的模型输入账本（FreeHand 风格）；loop 在调用前/工具后检测磁盘编辑并回载 |
| **compaction** | FreeHand 风格：`compact_threshold_tokens>0` 时用模型摘要旧历史并保留近期原文 |
| **ContentPart** | transcript/请求支持 `image_url` 多模态 part（看图） |
| **LogSink** | 独立审计日志；`FileLogSink` 写入会话目录 jsonl（不替代 transcript） |

```text
Session
  ├── Context（消息账本）
  ├── transcript.json（可编辑上下文；与 Context 同步）
  ├── prepare_model_input / after_tools / finish_turn_ok / try_revert_*
  └── LogSink（FileLogSink → <session_dir>/<id>.jsonl）
Agent::run → 只编排：load → add → prepare → complete → tools → after_tools
```

系统提示中的 `{transcript_path}` / `{image_part}` 在首条 System 写入前替换。多 Provider 转格式 / session.lock / 多端 sync 等不在本阶段。两个 `Agent` 即两个 Session，天然隔离。

### 事件契约（语义层优先）

字段建议：`v`、`session_id`、`seq`（会话内单调）、`type`、`step`（可选）、载荷。

| `type` | 何时 | 观察点 |
|--------|------|--------|
| `run_start` | `run` 开始 | 用户输入、model、max_steps |
| `message` | 消息入 Context | 用 `role` 区分；Assistant 可带 `tool_calls` |
| `model_tool_request` | Assistant 且含 `tool_calls`（可由 message 派生，便于 UI） | 模型决定调哪些工具 |
| `tool_result` | Tool 消息 / 工具返回 | 工具名、call_id、content、is_error |
| `model_final` | Assistant 且无 `tool_calls` | 最终答复 |
| `model_error` | `complete` 失败 | error |
| `run_end` | 正常结束 / 超步数 / 失败 | status、final 或 error |

实现时可只持久化 `run_*` + `message`，UI 侧再映射为 `model_tool_request` / `tool_result` / `model_final`；或序列化时直接写出派生名。**必须严格区分「发起工具」与「工具返回」。**

Token 级 delta（打字机效果）为第二阶段 Raw 层，不阻塞第一阶段语义事件。

### 日志 Sink

- 目录：仓库根目录 `会话/`（不存在则创建；建议 `.gitignore`）  
- 格式：JSON Lines（每行一个 `SessionEvent`）  
- 文件：一次 `run` 一个，如 `会话/<timestamp>_<session_id>.jsonl`  
- 第一期允许同步追加；若需避免磁盘拖住 loop，再改为内存队列异步刷盘（Sink 内完成，Core 仍只 emit）

### UI 实时通道

| 形态 | 通道 | 说明 |
|------|------|------|
| Flutter 同进程 FFI（当前方向） | C 回调 / Dart Stream | 与 OpenAI Agents SDK 的 stream/callback 同类；**不必用 SSE** |
| Web / 远程服务 | **SSE**（`text/event-stream`） | 与 OpenAI Responses 官方流式一致；单向推送步骤/工具进度 |
| 需浏览器上行（取消、人工确认工具） | WebSocket，或 SSE 下行 + REST 上行 | 控制面与事件面分离 |

`nar_agent_last_trace`（事后快照）可保留；实时 UI 应升级为过程事件流（如 `nar_agent_on_event`）。

### 与业界对齐（公开权威文档）

| 来源 | 做法 | 链接 |
|------|------|------|
| OpenAI Agents SDK | 双层流：Raw + `tool_called` / `tool_output` / `message_output_created` | [Streaming](https://openai.github.io/openai-agents-python/streaming/) |
| OpenAI Responses API | SSE + 类型化事件 + `sequence_number` | [Streaming responses](https://developers.openai.com/api/docs/guides/streaming-responses?api-mode=responses) |
| Anthropic Agent SDK | 消息流为主；tool result 以 UserMessage 回灌；可选 partial StreamEvent | [Agent loop](https://code.claude.com/docs/en/agent-sdk/agent-loop) |
| LangGraph | `astream_events`：`on_tool_start` / `on_tool_end` 等可过滤总线 | [astream_events](https://reference.langchain.com/python/langchain-core/runnables/base/Runnable/astream_events) |
| MS Agent Framework | Run / Function-calling Middleware 横切日志与流式，不改核心逻辑 | [Middleware](https://learn.microsoft.com/en-us/agent-framework/concepts/agents/middleware/) |

### 演进阶段

1. **Phase 1**：`Session` 事件框架 + Context 切点 `emit` + `FileEventSink`（`会话/*.jsonl`）+ 业务验收测试  
2. **Phase 2**：FFI `on_event` 喂 Flutter；若出现独立 HTTP 服务再加 `SseSink`  
3. **Phase 3**：多会话路由、按 `seq` 重放、取消 run 等控制面；可选 Raw token 流  

### 非目标（本方案不包含）

- 在 `agent_loop` 内直接写盘或开 HTTP  
- Skill 各自发明事件协议  
- 一上来引入消息中间件集群  

## Loop（摘要）

1. 写入用户消息  
2. 调用模型  
3. 若有 Tool Call：顺序执行工具，写回 Tool Result，继续循环  
4. 否则返回最终文本  

V0.2 增加 `bash` 工具：模型生成 Bash 命令，由 ProcessRunner 真实执行，用于 Markdown 等文件读写编辑；不内置 Markdown 解析引擎。验收测试走真实模型 API，并在临时目录中编辑知识库 Markdown 副本。

暂不包含 Memory、RAG、MCP、多 Agent、动态插件。会话事件与实时 UI 通道按上文「会话事件架构」分阶段落地。
