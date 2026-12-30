# RvelaEngine Agent MCP

A lightweight, live-editor MCP bridge for managing and testing RvelaEngine projects.

## Architecture

1. **RvelaEditor Agent Bridge** (`Editor/Source/Agent/AgentBridge.{h,cpp}`):
   - Localhost TCP JSON-lines server bound strictly to `127.0.0.1:47777` (on by default). Local applications can send commands that modify the open project.
   - Requests are queued on a background socket thread and executed safely on the Editor's main thread inside `EditorLayer::OnUpdate()`.
2. **Stdio MCP Server** (`Agent/mcp_server.py`):
   - Zero-dependency Python 3 MCP server using only the standard library.
   - Translates MCP tool calls into requests to the Editor Bridge (or spawns `RvelaEditor` with `--agent-bridge` via `launch_editor`).

## Editor startup

- **Manual toggle (when Editor is already open):** Open a project, then click `Tools -> Agent Bridge (Port 47777)` in the main menu bar.
- **CLI:** Launch `RvelaEditor.exe [--agent-port 47777] [--project path/to/Project.rproj]`. Use `--no-agent-bridge` to disable the bridge for this session.
- **From an Agent:** `launch_editor` reuses a reachable editor or opens the full visible editor. Pass `headless: true` to start a hidden instance for testing.

## MCP Client Configuration

Add the following entry to your MCP client configuration (e.g. `mcpServers`):

```json
{
  "mcpServers": {
    "rvela-editor": {
      "command": "python",
      "args": ["c:/RvelaEngine/Agent/mcp_server.py"]
    }
  }
}
```

Optional environment variables:
- `RVELA_MCP_HOST`: Bridge host (default `127.0.0.1`)
- `RVELA_MCP_PORT`: Bridge port (default `47777`)
- `RVELA_EDITOR_EXE`: Override path to `RvelaEditor.exe`

## Available Tools

- **Session:** `launch_editor`, `ping_editor`
- **Project & Scenes:** `get_project_info`, `open_project`, `list_scenes`, `open_scene`, `save_scene`, `list_assets`
- **Entities:** `list_entities`, `get_entity`, `create_entity`, `delete_entity`, `set_transform`
- **Testing & Inspection:** `play_mode` (`play`/`pause`/`stop`), `get_logs`, `capture_screenshot`
