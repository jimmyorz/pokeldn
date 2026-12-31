"""Choose a WS175C firmware revision without reserving it during a test build."""
import re
import sys
from pathlib import Path

PREFIX = "ws175c-plugin-"
BASE = r"(?:0|[1-9][0-9]{0,8})(?:\.(?:0|[1-9][0-9]{0,8})){2}"


def next_version(base, tags):
    if not re.fullmatch(BASE, base):
        raise ValueError("Expected a three-part numeric firmware version")
    current = tuple(map(int, base.split(".")))
    latest = (0, 0, 0, 0)
    for tag in tags:
        if not tag.startswith(PREFIX):
            continue
        version = tag[len(PREFIX):]
        if not re.fullmatch(BASE + r"\.[1-9][0-9]{0,8}", version):
            raise ValueError(f"Unexpected WS175C release tag: {tag}")
        latest = max(latest, tuple(map(int, version.split("."))))
    if current < latest[:3]:
        raise ValueError("Firmware base is older than the latest WS175C release")
    revision = latest[3] + 1 if current == latest[:3] else 1
    version = f"{base}.{revision}"
    if revision > 999999999 or len(version) > 31:
        raise ValueError("Firmware version exceeds supported length")
    return version


if __name__ == "__main__":
    print(next_version(Path(sys.argv[1]).read_text().rstrip("\n"), sys.stdin.read().splitlines()))
