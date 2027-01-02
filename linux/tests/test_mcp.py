"""Drives the real window through the MCP server: test_mcp.py <flightdeck program>."""

import base64
import json
import os
import re
import signal
import subprocess
import sys
import tempfile
import time
from pathlib import Path

program, here = Path(sys.argv[1]).resolve(), Path(__file__).resolve().parent

with tempfile.TemporaryDirectory(prefix="flightdeck-") as tmp:
    # Its own socket and home folder, so that it cannot touch a window the user has open.
    pid_file = Path(tmp, "pid")
    launcher = Path(tmp, "flightdeck")
    launcher.write_text(f'#!/bin/sh\necho $$ > "{pid_file}"\nexec "{program}" --mavlink 14999\n')
    launcher.chmod(0o755)
    home = Path(tmp, "home")  # recordings go to ~/flightdeck, and the launcher above has that name in tmp
    home.mkdir()
    env = {**os.environ, "XDG_RUNTIME_DIR": tmp, "HOME": str(home), "XDG_CONFIG_HOME": str(home / ".config"), "PATH": f"{tmp}:{os.environ['PATH']}"}
    if "DISPLAY" not in env:
        env |= {"QT_QPA_PLATFORM": "offscreen", "QT_QPA_PLATFORMTHEME": "none"}  # the GTK theme needs a display
    server = subprocess.Popen([sys.executable, here.parent / "flightdeck_mcp.py"], stdin=subprocess.PIPE,
                              stdout=subprocess.PIPE, text=True, env=env, cwd=tmp)

    def request(method, **params):
        server.stdin.write(json.dumps({"jsonrpc": "2.0", "id": 1, "method": method, "params": params}) + "\n")
        server.stdin.flush()
        return json.loads(server.stdout.readline())["result"]

    def call(tool, **arguments):
        result = request("tools/call", name=tool, arguments=arguments)
        assert not result.get("isError"), (tool, result)
        content = result["content"][0]
        return json.loads(content["text"]) if content["type"] == "text" else content

    def refused(tool, why, **arguments):
        result = request("tools/call", name=tool, arguments=arguments)
        assert result.get("isError") and why in result["content"][0]["text"], (tool, result)

    try:
        hello = request("initialize", protocolVersion="2025-06-18")
        assert hello["protocolVersion"] == "2025-06-18"
        # The version is written in three places.
        version = subprocess.run([program, "--version"], env=env, capture_output=True, text=True).stdout.split()[-1]
        package = re.search("<version>(.*)</version>", (here.parent / "package.xml").read_text())[1]
        assert hello["serverInfo"]["version"] == version == package, (hello, version, package)
        # Help and version need no display.
        bare = {k: v for k, v in env.items() if k not in ("DISPLAY", "WAYLAND_DISPLAY", "QT_QPA_PLATFORM")}
        for option, expected in (("--version", version), ("--help", "--mavlink")):
            shown = subprocess.run([program, option], env=bare, capture_output=True, text=True)
            assert shown.returncode == 0 and expected in shown.stdout, (option, shown)
        assert len(request("tools/list")["tools"]) == 9
        refused("state", "not running")
        refused("open", "Not found", files=["missing.ulg"])

        state = call("open", source="demo")
        assert state["run"] == 0 and state["runs"][0]["vehicles"] == ["px4_1", "px4_2"], state
        assert state["telemetry"]["rmse"] > 0

        state = call("open", files=[str(here / "flight.ulg")])
        assert state["runs"][2]["name"] == "flight.ulg" and state["run"] == 2 and not state["live"], state
        assert state["duration"] > 0 and state["signals"], state
        assert os.stat(Path(tmp, "flightdeck.sock")).st_mode & 0o077 == 0, "other users can reach the socket"

        # A renamed log opens, and every file says what is wrong with it.
        Path(tmp, "cut.log").write_bytes((here / "flight.ulg").read_bytes()[:-5])
        Path(tmp, "noise.ulg").write_bytes(b"noise")
        state = call("open", files=[str(Path(tmp, "cut.log"))])
        assert "cut.log: This recording ends" in state["message"] and "cut.log: Parts of" in state["message"], state
        call("close_run", run=3)
        refused("open", "noise.ulg: Not a recording", files=[str(Path(tmp, "noise.ulg"))])

        call("show", run=0)
        state = call("show", time=12, segment=[10, 15], window=10)
        assert state["time"] == 12 and state["segment"] == [10, 15] and not state["playing"], state
        refused("show", "There is no run 9", run=9)
        refused("show", "must be a number", time="noon")
        refused("show", "does not take", tiem=3)

        data = call("signals", names=["Tracking error", "Position down", "Reference down"], points=50)
        assert (data["from"], data["to"]) == (10, 15), data
        for curve in data["curves"].values():
            assert 10 < len(curve["time"]) <= 50 and 10 <= curve["time"][0] < curve["time"][-1] <= 15, curve
        # Thinning keeps the peak.
        assert abs(max(data["curves"]["Tracking error"]["value"]) - data["stats"]["peak_cm"]) < 0.01, data["stats"]
        refused("signals", "no signal", names=["Altitude"])

        result = call("compare", run_a=0, run_b=1)
        assert result["b"]["rmse_cm"] > result["a"]["rmse_cm"] > 0, result  # the baseline tracks worse
        assert call("state")["page"] == "compare"
        call("show", page="flight")

        png = base64.b64decode(call("screenshot")["data"])
        assert png.startswith(b"\x89PNG") and len(png) > 20_000, len(png)
        if len(sys.argv) > 2:
            Path(sys.argv[2]).write_bytes(png)

        refused("record", "cannot be recorded", on=True)
        call("export_csv", path="segment.csv")
        assert len(Path(tmp, "segment.csv").read_text().splitlines()) > 100
        refused("export_csv", "exists already", path="segment.csv")
        assert len(call("close_run", run=2)["runs"]) == 2

        # The command that launch files run switches the open window, without a display.
        def switch(folder):
            done = subprocess.run([program, "--project", folder], env=bare, cwd=tmp, capture_output=True, text=True, timeout=20)
            return done.returncode, done.stderr

        def project():
            state = call("state")
            return state["project"], state["task"]

        for folder, text in (("explore", "name = 'Explore'\ntask = 'exploration'\n"), ("control", "name = 'Control'\n"),
                             ("broken", "name = \n"), ("empty", None)):
            Path(tmp, folder).mkdir()
            if text:
                Path(tmp, folder, "flightdeck.toml").write_text(text)
        assert switch("explore") == (0, "") and project() == ("Explore", "exploration"), project()
        assert switch(Path(tmp, "control")) == (0, "") and project() == ("Control", "control"), project()
        for folder, expected, why in (("empty", 2, "no project file"), ("broken", 1, "line 1")):
            code, said = switch(folder)
            assert code == expected and why in said and project() == ("Control", "control"), (folder, code, said)
        call("open", source="mavlink")
        call("record", on=True)
        code, said = switch("explore")
        assert code == 1 and said.strip() and project() == ("Control", "control"), (code, said)
        call("record", on=False)
        refused("close_run", "Run 0 is the live source", run=0)
    finally:
        server.stdin.close()
        server.wait(5)
        if pid_file.exists():
            pid = int(pid_file.read_text())
            if Path(f"/proc/{pid}").exists():
                os.kill(pid, signal.SIGTERM)
            for _ in range(50):  # it must be gone before its folder is
                if not Path(f"/proc/{pid}").exists():
                    break
                time.sleep(0.1)
print("ok")
