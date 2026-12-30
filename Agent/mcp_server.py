#!/usr/bin/env python3
"""
Zero-dependency stdio MCP server for RvelaEngine.
Connects to RvelaEditor's local AgentBridge TCP server (127.0.0.1:47777 by default).
"""

import json
import os
import socket
import subprocess
import sys
import time
from pathlib import Path
from typing import Any, Dict, List, Optional, Tuple


DEFAULT_HOST = os.environ.get("RVELA_MCP_HOST", "127.0.0.1")
DEFAULT_PORT = int(os.environ.get("RVELA_MCP_PORT", "47777"))
REPO_ROOT = Path(__file__).resolve().parent.parent


def _obj_schema(
    properties: Dict[str, Any],
    required: Optional[List[str]] = None,
) -> Dict[str, Any]:
    schema: Dict[str, Any] = {
        "type": "object",
        "properties": properties,
        "additionalProperties": False,
    }
    if required:
        schema["required"] = required
    return schema


VEC3_SCHEMA = {
    "type": "array",
    "items": {"type": "number"},
    "minItems": 3,
    "maxItems": 3,
}


TOOLS: List[Dict[str, Any]] = [
    {
        "name": "launch_editor",
        "description": "Launch RvelaEditor with the Agent Bridge enabled and wait until it is ready.",
        "inputSchema": _obj_schema(
            {
                "project_path": {
                    "type": "string",
                    "description": "Optional path to a .rproj file to open on startup.",
                },
                "port": {
                    "type": "integer",
                    "description": f"TCP port for the Agent Bridge (default {DEFAULT_PORT}).",
                },
                "headless": {
                    "type": "boolean",
                    "description": "Hide the editor window for automated tests. By default the full editor is visible.",
                    "default": False,
                },
            }
        ),
    },
    {
        "name": "ping_editor",
        "description": "Check if RvelaEditor's Agent Bridge is running and reachable.",
        "inputSchema": _obj_schema({}),
    },
    {
        "name": "get_project_info",
        "description": "Get active project metadata and active scene state (name, path, EDIT/PLAY/PAUSE, dirty flag).",
        "inputSchema": _obj_schema({}),
    },
    {
        "name": "open_project",
        "description": "Open a .rproj project inside the running RvelaEditor.",
        "inputSchema": _obj_schema(
            {"path": {"type": "string", "description": "Path to the .rproj file."}},
            required=["path"],
        ),
    },
    {
        "name": "list_scenes",
        "description": "List all .rscene files in the active project's Assets directory.",
        "inputSchema": _obj_schema({}),
    },
    {
        "name": "open_scene",
        "description": "Load a .rscene file into the Editor (only allowed in EDIT mode).",
        "inputSchema": _obj_schema(
            {
                "path": {
                    "type": "string",
                    "description": "Absolute path or path relative to project/Assets.",
                }
            },
            required=["path"],
        ),
    },
    {
        "name": "save_scene",
        "description": "Save the active scene in EDIT mode.",
        "inputSchema": _obj_schema({}),
    },
    {
        "name": "list_assets",
        "description": "List asset files in the active project's Assets folder (excluding .rmeta/.meta).",
        "inputSchema": _obj_schema(
            {
                "directory": {
                    "type": "string",
                    "description": "Optional subdirectory relative to Assets (e.g. 'Scripts', 'Prefabs').",
                },
                "extension": {
                    "type": "string",
                    "description": "Optional extension filter (e.g. '.lua', '.rprefab').",
                },
            }
        ),
    },
    {
        "name": "list_entities",
        "description": "List all entities in the active scene with UUID, name, parent UUID, and component names.",
        "inputSchema": _obj_schema({}),
    },
    {
        "name": "get_entity",
        "description": "Get full serialized components and transform summary for an entity by UUID or name.",
        "inputSchema": _obj_schema(
            {
                "uuid": {"type": ["integer", "string"], "description": "Entity UUID."},
                "name": {"type": "string", "description": "Entity tag/name."},
            }
        ),
    },
    {
        "name": "create_entity",
        "description": "Create a new entity in the active scene.",
        "inputSchema": _obj_schema(
            {
                "name": {"type": "string", "description": "Entity name."},
                "position": {**VEC3_SCHEMA, "description": "Local [x, y, z] position."},
                "rotation": {**VEC3_SCHEMA, "description": "Local [x, y, z] Euler rotation in degrees."},
                "scale": {**VEC3_SCHEMA, "description": "Local [x, y, z] scale."},
                "parent_uuid": {"type": ["integer", "string"], "description": "Optional parent entity UUID."},
            },
            required=["name"],
        ),
    },
    {
        "name": "delete_entity",
        "description": "Delete an entity (and its children) from the active scene by UUID or name.",
        "inputSchema": _obj_schema(
            {
                "uuid": {"type": ["integer", "string"], "description": "Entity UUID."},
                "name": {"type": "string", "description": "Entity tag/name."},
            }
        ),
    },
    {
        "name": "set_transform",
        "description": "Update an entity's TransformComponent (position, rotation, scale) by UUID or name.",
        "inputSchema": _obj_schema(
            {
                "uuid": {"type": ["integer", "string"], "description": "Entity UUID."},
                "name": {"type": "string", "description": "Entity tag/name."},
                "position": {**VEC3_SCHEMA, "description": "Local [x, y, z] position."},
                "rotation": {**VEC3_SCHEMA, "description": "Local [x, y, z] Euler rotation in degrees."},
                "scale": {**VEC3_SCHEMA, "description": "Local [x, y, z] scale."},
            }
        ),
    },
    {
        "name": "play_mode",
        "description": "Control Play Mode in the Editor: 'play', 'pause', or 'stop'.",
        "inputSchema": _obj_schema(
            {
                "action": {
                    "type": "string",
                    "enum": ["play", "pause", "stop"],
                    "description": "Play mode transition to trigger.",
                }
            },
            required=["action"],
        ),
    },
    {
        "name": "get_logs",
        "description": "Read recent Editor console logs (including Lua logs) and severity counts.",
        "inputSchema": _obj_schema(
            {
                "limit": {"type": "integer", "description": "Maximum number of messages to return (default 100)."},
                "level": {
                    "type": "string",
                    "enum": ["trace", "debug", "info", "warn", "error", "critical", "lua"],
                    "description": "Optional log level filter.",
                },
                "clear": {"type": "boolean", "description": "Clear the console buffer after reading."},
            }
        ),
    },
    {
        "name": "capture_screenshot",
        "description": "Capture the active Viewport render texture to a PNG file and return its path and dimensions.",
        "inputSchema": _obj_schema(
            {
                "output_path": {
                    "type": "string",
                    "description": "Optional output PNG path. Defaults to <Project>/Temp/agent_screenshot.png.",
                }
            }
        ),
    },
]


_active_port = DEFAULT_PORT


def find_editor_executable() -> Optional[Path]:
    env_exe = os.environ.get("RVELA_EDITOR_EXE")
    if env_exe:
        p = Path(env_exe)
        if p.is_file():
            return p

    candidates = [
        REPO_ROOT / "Binaries" / "windows-x86_64" / "Debug" / "RvelaEditor" / "RvelaEditor.exe",
        REPO_ROOT / "Binaries" / "windows-x86_64" / "Release" / "RvelaEditor" / "RvelaEditor.exe",
        REPO_ROOT / "Binaries" / "windows-x86_64" / "Dist" / "RvelaEditor" / "RvelaEditor.exe",
        REPO_ROOT / "Binaries" / "linux-x86_64" / "Debug" / "RvelaEditor" / "RvelaEditor",
        REPO_ROOT / "Binaries" / "linux-x86_64" / "Release" / "RvelaEditor" / "RvelaEditor",
    ]
    existing = [c for c in candidates if c.is_file()]
    if not existing:
        return None
    return max(existing, key=lambda p: p.stat().st_mtime)


def call_bridge(method: str, params: Dict[str, Any], port: Optional[int] = None, timeout: float = 16.0) -> Tuple[bool, Any]:
    target_port = port if port is not None else _active_port
    payload = json.dumps({"method": method, "params": params}) + "\n"

    try:
        with socket.create_connection((DEFAULT_HOST, target_port), timeout=timeout) as sock:
            sock.sendall(payload.encode("utf-8"))
            chunks: List[bytes] = []
            while True:
                data = sock.recv(65536)
                if not data:
                    break
                chunks.append(data)
                if b"\n" in data:
                    break
    except OSError as exc:
        return False, (
            f"Could not connect to RvelaEditor Agent Bridge at {DEFAULT_HOST}:{target_port} ({exc}). "
            "Either enable 'Tools -> Agent Bridge' in RvelaEditor, or call the 'launch_editor' tool first."
        )

    raw = b"".join(chunks).decode("utf-8", errors="replace").strip()
    if not raw:
        return False, "Empty response from RvelaEditor Agent Bridge."

    first_line = raw.splitlines()[0]
    try:
        resp = json.loads(first_line)
    except json.JSONDecodeError as exc:
        return False, f"Invalid JSON from Agent Bridge: {exc} (raw: {first_line[:200]})"

    if not resp.get("ok", False):
        return False, resp.get("error", "Unknown error from Agent Bridge")

    return True, resp.get("result", {})


def handle_launch_editor(args: Dict[str, Any]) -> Tuple[bool, Any]:
    global _active_port
    port = int(args.get("port", _active_port))
    _active_port = port

    # If already reachable, return immediately.
    ok, res = call_bridge("ping", {}, port=port, timeout=1.0)
    if ok:
        return True, {"already_running": True, **res}

    exe_path = find_editor_executable()
    if exe_path is None:
        return False, (
            "RvelaEditor executable not found under Binaries/. "
            "Build RvelaEditor first or set RVELA_EDITOR_EXE."
        )

    cmd = [str(exe_path), "--agent-bridge", "--agent-port", str(port)]
    if args.get("headless", False):
        cmd.append("--headless")
    project_path = args.get("project_path")
    if project_path:
        cmd.extend(["--project", str(project_path)])

    popen_kwargs: Dict[str, Any] = {
        "cwd": str(exe_path.parent),
        "stdout": subprocess.DEVNULL,
        "stderr": subprocess.DEVNULL,
    }
    if os.name == "nt":
        popen_kwargs["creationflags"] = subprocess.DETACHED_PROCESS | subprocess.CREATE_NEW_PROCESS_GROUP

    try:
        proc = subprocess.Popen(cmd, **popen_kwargs)
    except OSError as exc:
        return False, f"Failed to start RvelaEditor: {exc}"

    deadline = time.monotonic() + 15.0
    while time.monotonic() < deadline:
        ok, res = call_bridge("ping", {}, port=port, timeout=1.0)
        if ok:
            return True, {"pid": proc.pid, "launched": True, **res}
        if proc.poll() is not None:
            return False, f"RvelaEditor exited prematurely with code {proc.returncode}"
        time.sleep(0.25)

    return False, f"Timed out waiting for RvelaEditor Agent Bridge on port {port}"


def handle_tool_call(name: str, arguments: Dict[str, Any]) -> Dict[str, Any]:
    if name == "launch_editor":
        ok, data = handle_launch_editor(arguments)
    elif name == "ping_editor":
        ok, data = call_bridge("ping", {})
    else:
        known = {t["name"] for t in TOOLS}
        if name not in known:
            ok, data = False, f"Unknown tool: {name}"
        else:
            ok, data = call_bridge(name, arguments)

    text = data if isinstance(data, str) else json.dumps(data, indent=2, ensure_ascii=False)
    return {
        "content": [{"type": "text", "text": text}],
        "isError": not ok,
    }


def send_response(msg_id: Any, result: Optional[Any] = None, error: Optional[Dict[str, Any]] = None) -> None:
    payload: Dict[str, Any] = {"jsonrpc": "2.0", "id": msg_id}
    if error is not None:
        payload["error"] = error
    else:
        payload["result"] = result
    sys.stdout.write(json.dumps(payload, ensure_ascii=False) + "\n")
    sys.stdout.flush()


def read_message() -> Optional[Dict[str, Any]]:
    while True:
        line = sys.stdin.readline()
        if line == "":
            return None
        stripped = line.lstrip("\ufeff").strip()
        if not stripped:
            continue

        if stripped.lower().startswith("content-length:"):
            length = int(stripped.split(":", 1)[1].strip())
            while True:
                header_line = sys.stdin.readline()
                if header_line in ("", "\n", "\r\n"):
                    break
            body = sys.stdin.read(length).lstrip("\ufeff")
            return json.loads(body)

        return json.loads(stripped)


def main() -> int:
    if hasattr(sys.stdin, "reconfigure"):
        sys.stdin.reconfigure(encoding="utf-8")
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8")

    while True:
        try:
            msg = read_message()
        except Exception as exc:
            sys.stderr.write(f"[rvela-mcp] Failed to parse input: {exc}\n")
            sys.stderr.flush()
            continue

        if msg is None:
            break

        method = msg.get("method")
        msg_id = msg.get("id")
        params = msg.get("params") or {}

        if msg_id is None:
            # Notification (e.g., notifications/initialized) requires no response.
            continue

        if method == "initialize":
            send_response(
                msg_id,
                {
                    "protocolVersion": "2024-11-05",
                    "capabilities": {"tools": {}},
                    "serverInfo": {"name": "rvela-editor-mcp", "version": "0.1.0"},
                },
            )
        elif method == "ping":
            send_response(msg_id, {})
        elif method == "tools/list":
            send_response(msg_id, {"tools": TOOLS})
        elif method == "tools/call":
            tool_name = params.get("name", "")
            tool_args = params.get("arguments") or {}
            send_response(msg_id, handle_tool_call(tool_name, tool_args))
        else:
            send_response(
                msg_id,
                error={"code": -32601, "message": f"Method not found: {method}"},
            )

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
