#!/usr/bin/env python3
"""Replay scripted IMU, touch and keyboard input through the Host simulator
and assert on the final model state. Run from the workspace root:

    python3 projects/tilt_cascade/tests/run_scenarios.py
"""
from __future__ import annotations

import json
import math
import subprocess
import sys
import tempfile
from pathlib import Path

PROJECT = Path(__file__).resolve().parents[1]
WORKSPACE = PROJECT.parents[1]
# Raw sensor values the Board would send; game_config.h maps screen y = -sensor y.
UPRIGHT = (0.0, 1.0, 0.0)
TICK_HZ = 30


def imu(frame: int, x: float, y: float, z: float) -> dict[str, object]:
    return {"frame": frame, "type": "imu", "x": x, "y": y, "z": z}


def run(name: str, events: list[dict[str, object]], frames: int) -> tuple[dict, Path]:
    work = Path(tempfile.mkdtemp(prefix=f"tilt_{name}_"))
    scenario, state = work / "scenario.json", work / "state.json"
    scenario.write_text(json.dumps({"events": events}), encoding="utf-8")
    subprocess.run([sys.executable, str(WORKSPACE / "mosaico.py"), "game", "sim",
                    "--project", str(PROJECT), "--headless", "--frames", str(frames),
                    "--scenario", str(scenario), "--state-output", str(state)],
                   check=True, capture_output=True, text=True, cwd=WORKSPACE)
    frame = work / "frame.png"
    frame.write_bytes((PROJECT / "build-host" / "frame.png").read_bytes())
    return json.loads(state.read_text(encoding="utf-8")), frame


def steady(x: float, y: float, z: float, frames: int, start: int = 0) -> list[dict]:
    return [imu(f, x, y, z) for f in range(start, start + frames)]


def check(name: str, condition: bool, detail: str, failures: list[str]) -> None:
    print(f"{'PASS' if condition else 'FAIL'} {name}: {detail}")
    if not condition:
        failures.append(name)


def ball_pixels_near(frame: Path, cx: int, cy: int, radius: int) -> int:
    from PIL import Image  # Pillow is already a Host simulator dependency.
    image = Image.open(frame).convert("RGB")
    count = 0
    for y in range(cy - radius, cy + radius + 1):
        for x in range(cx - radius, cx + radius + 1):
            if (x - cx) ** 2 + (y - cy) ** 2 > radius * radius:
                continue
            if 0 <= x < image.width and 0 <= y < image.height and max(image.getpixel((x, y))) > 160:
                count += 1
    return count


def main() -> int:
    failures: list[str] = []

    state, _ = run("tilt_right", steady(-1.0, 0.0, 0.0, 120), 120)
    check("imu tilt right", state["input"] == "imu" and state["center_x"] > 380,
          f"center_x={state['center_x']} gravity_x={state['gravity_x']}", failures)

    state, _ = run("tilt_up", steady(0.0, -1.0, 0.0, 120), 120)
    check("imu tilt toward top", state["center_y"] < 60, f"center_y={state['center_y']}", failures)

    state, _ = run("flat", steady(0.0, 0.0, 1.0, 60), 60)
    check("flat device holds balls", state["center_y"] < 40 and state["mean_speed"] < 20,
          f"center_y={state['center_y']} speed={state['mean_speed']}", failures)

    events = steady(*UPRIGHT, 70) + [imu(70, 0.0, 3.0, 0.0)] + steady(*UPRIGHT, 10, 71)
    state, _ = run("shake", events, 76)
    check("shake scatters", state["shakes"] == 1 and state["center_y"] < 420,
          f"shakes={state['shakes']} center_y={state['center_y']}", failures)

    spin = steady(*UPRIGHT, 60)
    for f in range(60, 90):
        # Screen gravity angle turns clockwise at 2.5 rad/s; the sensor reads
        # the opposite of gravity, with its y axis flipped relative to the screen.
        angle = math.pi / 2 + 2.5 * (f - 60) / TICK_HZ
        spin.append(imu(f, -math.cos(angle), math.sin(angle), 0.0))
    state, _ = run("swirl", spin, 90)
    check("rotation drives swirl", 2.0 < state["swirl"] < 3.0, f"swirl={state['swirl']}", failures)

    touch = steady(*UPRIGHT, 70) + [{"frame": 70, "type": "pointer", "track_id": 0,
                                    "x": 240, "y": 466, "pressed": True}]
    touch += steady(*UPRIGHT, 20, 70)
    state, frame = run("touch", touch, 90)
    inside = ball_pixels_near(frame, 240, 466, 26)
    check("touch pushes balls away", state["touches"] == 1 and inside == 0,
          f"touches={state['touches']} bright_pixels_inside={inside}", failures)

    keys = [{"frame": 0, "type": "action", "code": "right", "pressed": True}]
    state, _ = run("keys", keys, 120)
    check("keyboard tilt in simulator", state["input"] == "keys" and state["center_x"] > 380,
          f"input={state['input']} center_x={state['center_x']}", failures)

    print("all scenarios passed" if not failures else f"failed: {', '.join(failures)}")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
