#!/usr/bin/env python3
"""Install or update FlightDeck Linux on Ubuntu 24.04, for the current user.

    curl -fsSL https://raw.githubusercontent.com/riccardo-enr/FlightDeck/main/install.py | python3 -

It builds the latest release, or the one chosen with --version. Run from a checkout, it installs that
checkout instead.
"""

import argparse
import io
import os
import re
import shlex
import subprocess
import sys
import tarfile
import tempfile
import urllib.error
import urllib.request
from pathlib import Path

REPO = "https://github.com/riccardo-enr/FlightDeck"
ROS = Path("/opt/ros/jazzy")
HOME = Path.home()
PREFIX = HOME / ".local/opt/flightdeck"


def latest_release() -> str:
    # GitHub redirects this page to the release's tag, or to the empty list when there is none.
    with urllib.request.urlopen(f"{REPO}/releases/latest", timeout=60) as response:
        _, found, tag = response.url.partition("/releases/tag/")
    return tag if found else "main"


def source_tree(tmp: Path, version: str | None) -> Path:
    script = globals().get("__file__")  # Not set when piped into python3.
    if not version and script and (Path(script).resolve().parent / "linux/CMakeLists.txt").exists():
        return Path(script).resolve().parent
    ref = f"v{version}" if version and version[0].isdigit() else version or latest_release()
    print(f"Downloading FlightDeck {ref}", flush=True)
    try:
        with urllib.request.urlopen(f"{REPO}/archive/{ref}.tar.gz", timeout=60) as response:
            archive = response.read()
    except urllib.error.HTTPError as error:
        sys.exit(f"FlightDeck {ref} could not be downloaded: {error}. The versions are listed at {REPO}/releases")
    with tarfile.open(fileobj=io.BytesIO(archive)) as tar:
        tar.extractall(tmp, filter="data")
    return next(tmp.glob("FlightDeck-*"))


def packages(source: Path) -> list[str]:
    """The install page's own list, so that there is only one to maintain."""
    page = source / "docs/manual/linux/install.md"
    if not page.exists():  # Releases up to 0.2.3 have the list in the README.
        page = source / "README.md"
    command = re.search(r"^sudo apt install (build-essential(?:.*\\\n)*.*)$", page.read_text(), re.M)
    if not command:
        sys.exit(f"The package list was not found in {page.name}.")
    return command[1].replace("\\\n", " ").split()


def installed(package: str) -> bool:
    query = ["dpkg-query", "-W", "-f=${db:Status-Abbrev}", package]
    return subprocess.run(query, capture_output=True, text=True).stdout.startswith("ii")


def find_px4_ws(chosen: Path | None) -> Path | None:
    for ws in [chosen] if chosen else [*sorted(HOME.glob("px4/px4_ws*"), reverse=True), HOME / "px4_ws"]:
        ws = ws.expanduser().resolve()
        if (ws / "install/setup.bash").exists() and any(ws.glob("install/**/px4_msgsConfig.cmake")):
            return ws
    if chosen:
        sys.exit(f"No built px4_msgs in {chosen}. Run colcon build there first.")
    return None


def main() -> None:
    parser = argparse.ArgumentParser(description="Install FlightDeck Linux.")
    parser.add_argument("--px4-ws", type=Path, help="workspace with a built px4_msgs (default: the last ~/px4/px4_ws* by name, or ~/px4_ws)")
    parser.add_argument("--no-ros", action="store_true", help="build for MAVLink and logs only")
    parser.add_argument("--version", help="release to install, such as 0.1.0, or main for the newest code (default: the latest release)")
    args = parser.parse_args()

    ws = None
    if not args.no_ros and (ROS / "setup.bash").exists():
        ws = find_px4_ws(args.px4_ws)
    elif args.px4_ws:
        sys.exit("--px4-ws needs ROS 2 Jazzy, and cannot be used with --no-ros.")
    print(f"ROS 2 build with px4_msgs from {ws}" if ws else "MAVLink-only build: no ROS 2 topics or MCAP", flush=True)

    with tempfile.TemporaryDirectory(prefix="flightdeck-") as tmp:
        source = source_tree(Path(tmp), args.version)
        needed = packages(source) + (["ros-jazzy-rosbag2-storage-mcap"] if ws else [])
        missing = [p for p in needed if not installed(p)]
        if missing:
            print("Installing", *missing, flush=True)
            subprocess.run(["sudo", "apt-get", "update"], check=True)
            subprocess.run(["sudo", "apt-get", "install", "-y", *missing], check=True)

        setups = [ROS / "setup.bash", ws / "install/setup.bash"] if ws else []
        sourcing = "".join(f"source {shlex.quote(str(s))}\n" for s in setups)
        # Another ROS distribution or Python in the caller's shell must not leak into the build.
        leaky = ("AMENT_", "CMAKE_", "COLCON_", "ROS_", "PYTHON", "LD_LIBRARY_PATH", "CONDA_")
        env = {k: v for k, v in os.environ.items() if not k.startswith(leaky)}
        env["PATH"] = "/usr/bin:/bin:/usr/sbin:/sbin"
        build = shlex.quote(f"{tmp}/build")
        script = f"""{sourcing}set -e
cmake -S {shlex.quote(str(source / "linux"))} -B {build} -DBUILD_TESTING=OFF \
  -DFLIGHTDECK_ROS={"ON" if ws else "OFF"} -DCMAKE_INSTALL_PREFIX={shlex.quote(str(PREFIX))}
cmake --build {build} -j"$(nproc)"
cmake --install {build}
"""
        subprocess.run(["bash", "-c", script], env=env, check=True)

        binary = PREFIX / ("lib/flightdeck_linux/flightdeck" if ws else "bin/flightdeck")
        launcher = HOME / ".local/bin/flightdeck"
        launcher.parent.mkdir(parents=True, exist_ok=True)
        # The app's own updates reuse this choice. Empty means built without ROS 2.
        chosen = f"export FLIGHTDECK_PX4_WS={shlex.quote(str(ws or ''))}\n"
        launcher.write_text(f'#!/bin/bash\n{sourcing}{chosen}exec {shlex.quote(str(binary))} "$@"\n')
        launcher.chmod(0o755)
        mcp = launcher.with_name("flightdeck-mcp")
        mcp.write_text((source / "linux/flightdeck_mcp.py").read_text())
        mcp.chmod(0o755)

        packaging = source / "linux/packaging"
        entry = (packaging / "flightdeck.desktop").read_text().replace("Exec=flightdeck", f'Exec="{launcher}"')
        for path, text in {
            HOME / ".local/share/applications/flightdeck.desktop": entry,
            HOME / ".local/share/icons/hicolor/scalable/apps/flightdeck.svg": (packaging / "flightdeck.svg").read_text(),
        }.items():
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text)

    print(f"\nInstalled {launcher}\nTry it with: flightdeck --demo")
    if str(launcher.parent) not in os.environ.get("PATH", "").split(":"):
        print(f"{launcher.parent} is not on your PATH. Log in again, or use the full path.")


if __name__ == "__main__":
    try:
        main()
    except subprocess.CalledProcessError as error:
        sys.exit(f"FlightDeck was not installed: a command failed with exit code {error.returncode}. See above.")
