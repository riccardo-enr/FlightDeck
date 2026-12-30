#!/usr/bin/env python3
"""MCP server that lets Claude drive the FlightDeck window and read its data.

    claude mcp add --scope user flightdeck -- flightdeck-mcp

It passes each tool call to the socket in linux/src/remote.cpp. No tool can reach the vehicle.
"""

import getpass
import json
import os
import shutil
import socket
import subprocess
import sys
import time
from pathlib import Path

PROTOCOLS = ["2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05"]  # newest first
# The second is Qt's own fallback.
SOCKET = Path(os.environ.get("XDG_RUNTIME_DIR") or f"/tmp/runtime-{getpass.getuser()}") / "flightdeck.sock"

NUMBER, INTEGER, STRING, BOOLEAN = ({"type": t} for t in ("number", "integer", "string", "boolean"))


def about(schema: dict, text: str) -> dict:
    return {**schema, "description": text}


def tool(name: str, description: str, properties: dict | None = None, required: tuple = (), reads: bool = False) -> dict:
    schema = {"type": "object", "properties": properties or {}, "required": list(required), "additionalProperties": False}
    return {"name": name, "description": description, "inputSchema": schema,
            "annotations": {"readOnlyHint": reads, "destructiveHint": False, "openWorldHint": False}}


TOOLS = [
    tool("open", "Open recordings in the FlightDeck window, or choose its live source. Starts FlightDeck if it is not "
         "running. The last recording to load becomes the run shown. Returns the state.", {
             "files": about({"type": "array", "items": STRING}, "Paths to .ulg, .tlog or .mcap files, or rosbag2 directories"),
             "source": about({"type": "string", "enum": ["ros", "mavlink", "demo"]},
                             "Live source. Changing it discards the live data in memory"),
         }),
    tool("state", "What the window shows: runs, vehicles, telemetry at the cursor, tracking error (rmse and peak, cm) over "
         "the segment or else the visible window, the signals with data, and moments such as error peaks and mode changes. "
         "All times are seconds from the start of the run. Run 0 is the live source.", reads=True),
    tool("show", "Change what the window shows. Leave out anything that should stay as it is. Returns the state.", {
        "page": {"type": "string", "enum": ["flight", "compare"]},
        "run": INTEGER,
        "vehicle": about(INTEGER, "Index in the run's vehicles"),
        "time": about(NUMBER, "Move the cursor here, s. Pauses playback"),
        "segment": about({"type": "array", "items": NUMBER, "maxItems": 2}, "[from, to] in s to measure only that part, or [] to clear it"),
        "window": about(NUMBER, "Length of the visible plots, 1 to 600 s"),
        "playing": BOOLEAN,
        "speed": about(NUMBER, "Playback speed, 0.1 to 10"),
    }),
    tool("signals", "Signal curves of the shown run and vehicle as numbers, with statistics over the same part.", {
        "names": about({"type": "array", "items": STRING},
                       "Names from the state's signals. Also Position north, east or down, and Reference north, east or down, in m NED. "
                       "Leave empty for statistics only"),
        "from": about(NUMBER, "s. Default: the segment, or else the visible window"),
        "to": NUMBER,
        "points": about(INTEGER, "Most points per curve, 2 to 2000, default 200. Longer curves keep the lowest and highest value of each stretch"),
    }, reads=True),
    tool("compare", "Compare two runs on the Compare page, over the part where run B follows the same reference as run A. If run A "
         "is the run shown, only its segment or visible window is compared, so set those first.", {
             "run_a": INTEGER, "run_b": INTEGER, "vehicle_a": INTEGER, "vehicle_b": INTEGER,
         }, ("run_a", "run_b")),
    tool("screenshot", "The FlightDeck window as an image.", reads=True),
    tool("record", "Start or stop recording the live source to ~/flightdeck/recordings.", {"on": BOOLEAN}, ("on",)),
    tool("export_csv", "Save the segment, or else the whole run, of the shown vehicle as CSV. Never overwrites a file.",
         {"path": STRING}, ("path",)),
    tool("close_run", "Close a recording in the window. The file is kept. Later runs move down by one.", {"run": INTEGER}, ("run",)),
]


class Failure(Exception):
    """Something Claude should read and act on."""


def ask(what: str, **arguments) -> dict:
    with socket.socket(socket.AF_UNIX) as s:
        s.settimeout(30)
        try:
            s.connect(str(SOCKET))
        except (FileNotFoundError, ConnectionRefusedError):
            raise Failure("FlightDeck is not running. The open tool starts it.") from None
        s.sendall(json.dumps({**arguments, "do": what}).encode() + b"\n")
        line = s.makefile("rb").readline()
    if not line:
        raise Failure("FlightDeck closed before it answered.")
    reply = json.loads(line)
    if "error" in reply:
        raise Failure(reply["error"])
    return reply


def running() -> bool:
    try:
        ask("state")
        return True
    except Failure:
        return False


def desktop() -> dict:
    """The environment, with the display of the desktop session if Claude runs in a terminal without one."""
    names = ("DISPLAY", "WAYLAND_DISPLAY", "XAUTHORITY")
    if os.environ.get("DISPLAY") or os.environ.get("WAYLAND_DISPLAY") or not shutil.which("systemctl"):
        return {**os.environ}
    shown = subprocess.run(["systemctl", "--user", "show-environment"], capture_output=True, text=True).stdout
    pairs = (line.split("=", 1) for line in shown.splitlines() if "=" in line)
    return {**os.environ, **{k: v for k, v in pairs if k in names}}


def start() -> None:
    local = Path.home() / ".local/bin/flightdeck"  # not on the PATH of every program that starts Claude
    program = shutil.which("flightdeck") or (str(local) if local.exists() else None)
    if not program:
        raise Failure("The flightdeck command was not found. Install FlightDeck first.")
    process = subprocess.Popen([program], env=desktop(), stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                               stderr=subprocess.DEVNULL, start_new_session=True)  # the window outlives this server
    deadline = time.monotonic() + 20
    while not running():
        if process.poll() is not None:
            raise Failure(f"FlightDeck quit with exit code {process.returncode}. Run `flightdeck` in a terminal to see why.")
        if time.monotonic() > deadline:
            raise Failure("FlightDeck started but cannot be driven. This may be a version without that feature: update it.")
        time.sleep(0.1)


def open_runs(files: list[str] = (), source: str = "") -> dict:
    paths = [Path(f).expanduser().resolve() for f in files]
    if missing := [str(p) for p in paths if not p.exists()]:
        raise Failure("Not found: " + ", ".join(missing))
    if not running():
        start()
    before = len(ask("state")["runs"])
    state = ask("open", files=[str(p) for p in paths], source=source)
    before = max(before, len(state["runs"]))  # the simulation adds a run of its own
    deadline = time.monotonic() + 120
    while state["loading"] and time.monotonic() < deadline:
        time.sleep(0.1)
        state = ask("state")
    if state["loading"]:
        raise Failure("Still loading. Ask for the state later.")
    if len(state["runs"]) < before + len(paths):
        raise Failure(state["message"] or "Not every file could be opened.")
    if source and not paths:  # vehicles appear with their first message
        for _ in range(10):
            if state["runs"][0]["vehicles"]:
                break
            time.sleep(0.1)
            state = ask("state")
    return state


def call(name: str, arguments: dict) -> list[dict]:
    if name == "screenshot":
        return [{"type": "image", "data": ask("screenshot")["png"], "mimeType": "image/png"}]
    if name == "open":
        result = open_runs(**arguments)
    elif name == "export_csv":
        result = ask("export", path=str(Path(arguments["path"]).expanduser().resolve()))
    elif name == "close_run":
        result = ask("close", **arguments)
    else:
        result = ask(name, **arguments)
    return [{"type": "text", "text": json.dumps(result, ensure_ascii=False)}]


def answer(method: str, params: dict) -> dict | None:
    if method == "initialize":
        wanted = params.get("protocolVersion")
        return {"protocolVersion": wanted if wanted in PROTOCOLS else PROTOCOLS[0], "capabilities": {"tools": {}},
                "serverInfo": {"name": "flightdeck", "version": "0.1.0"}}
    if method == "ping":
        return {}
    if method == "tools/list":
        return {"tools": TOOLS}
    if method == "tools/call":
        name, arguments = params.get("name"), params.get("arguments") or {}
        known = next((t["inputSchema"] for t in TOOLS if t["name"] == name), None)
        try:
            if known is None:
                raise Failure(f"There is no tool {name}.")
            if unknown := arguments.keys() - known["properties"].keys():
                raise Failure(f"{name} does not take {', '.join(sorted(unknown))}.")
            if missing := set(known["required"]) - arguments.keys():
                raise Failure(f"{name} needs {', '.join(sorted(missing))}.")
            return {"content": call(name, arguments)}
        except (Failure, OSError, TypeError, ValueError) as error:
            return {"content": [{"type": "text", "text": str(error)}], "isError": True}
    return None


def main() -> None:
    for line in sys.stdin:
        try:
            message = json.loads(line)
        except ValueError:
            continue
        if not isinstance(message, dict) or "id" not in message or "method" not in message:
            continue  # notifications need no answer
        result = answer(message["method"], message.get("params") or {})
        reply = {"result": result} if result is not None else {"error": {"code": -32601, "message": "Method not found"}}
        print(json.dumps({"jsonrpc": "2.0", "id": message["id"], **reply}), flush=True)


if __name__ == "__main__":
    main()
