# Tilt Cascade

A motion toy: 600 rainbow balls (6 px) roll, pile up and cascade through a field
of pegs as the device is tilted, driven by the BMI270 accelerometer.

**Platform:** a game for **ESP-Mosaico**, a round-screen device built on Espressif's
**ESP32-S31** chip. It needs the device's BMI270 accelerometer.

**Build:** this project builds only inside the
[ESP-Mosaico Vibe workspace](https://github.com/esp-mosaico/esp-mosaico-vibe).
Clone it into the workspace's `projects/` folder as `tilt_cascade`:

```sh
git clone https://github.com/miladnayebi/tilt-cascade.git projects/tilt_cascade
```

The commands below then run from the workspace root.

| Input | Effect |
| --- | --- |
| Tilt | Gravity follows the device; upright the balls pour down, flat they rest. |
| Shake | A sharp jolt (> ~0.85 g off the smoothed reading) flings the balls up. |
| Rotate | Turning the device swirls the balls around the centre. |
| Touch (2 fingers) | Each finger is a 34 px pusher that parts and sweeps balls. |

The Mosaico Board forwards accelerometer samples only (every 20 ms), so the swirl
is derived from how fast gravity turns rather than from gyro samples. Sensor to
screen axis mapping lives in `components/app_game_runtime/private/game_config.h`
and has been verified on an ESP-Mosaico board for both tilt axes.

Host simulator keys (no IMU there): **A/D/W/S** tilt toward left/right/up/down,
**Q/E** rotate, **F** shake, **Shift** lay flat, **Enter** restart, **P** pause.
A real IMU sample hands control back to the sensor. Scripted behaviour checks:

```sh
python3 projects/tilt_cascade/tests/run_scenarios.py
```

From the workspace root:

```sh
python mosaico.py game sim --project projects/tilt_cascade
python mosaico.py game sim --project projects/tilt_cascade --headless --frames 120
python mosaico.py game build --project projects/tilt_cascade
python mosaico.py iris system-update --project projects/tilt_cascade
```

Run `python mosaico.py recover` before first installation on a blank or unverified
device. New applications, changed layouts or external resources use
`iris system-update`. The immutable Vibe Mode partitions and OTA routing are
already configured; the engine starts Iris and accepts the image after its first
frame. USB High-Speed remains owned by Iris. Physical input/display behavior
still requires device validation after Host checks.

To add an Iris UART link, run from the generated project directory with ESP-IDF
activated:

```sh
idf.py -B build-uart -D SDKCONFIG_DEFAULTS=sdkconfig.uart.defaults build
```

For USB Serial/JTAG, replace `uart` with `usj` in the build directory and overlay
filename. The game CMake helper loads its base defaults before the selected
overlay. These optional overlays retain the default transports. UART uses the
UART0 console pins at 115200 baud. Separate build directories keep each generated
`sdkconfig` independent; changing defaults does not override an existing config.

- `components/app_game`: pure C ball physics (`app_game_physics.c`), motion cues
  from the accelerometer (`app_game_motion.c`) and the public model API.
- `components/app_game_runtime`: Engine input/lifecycle adapter, IMU axis mapping,
  Host keyboard tilt (`tilt_keys.c`), rendering and JSON.
- `tests/run_scenarios.py`: Host replays for tilt, flat, shake, swirl, touch and keys.
- `components/app_game_runtime/private/game_config.h`: identity, pixel dimensions
  and tick frequency; never included by another component.
- `main/game_entry.c`: selects the adapter for the unchanged Engine module ABI.
- `game.sim.json`: explicit list of the same sources used by the Host module.

Dependencies flow `main -> app_game_runtime -> app_game`, with the Engine as a
platform dependency of the runtime. The model never depends on its caller or on
rendering. Public headers live under each component's `include/`; internal state
and configuration stay private. Component READMEs document contracts and usage.

Keep new application components cohesive and prefixed `app_`; keep dependencies
acyclic and entry points limited to composition/startup. Exchange handles and
value snapshots, never extern business globals or private structures. Keep public
API comments within three lines; put detailed contracts in the component README
and document units/ranges beside fields. Add an
abstraction only when a concrete independent responsibility requires it.
Third-party code retains upstream names. Pins and workspace overrides live in
`main/idf_component.yml` and the root CMake configuration. Apply local patches in
a dedicated dependency checkout selected by `override_path`; never edit
`managed_components/` in place. The prefix hook checks naming;
code review and behavior tests establish architectural and API correctness.

Git, editor and hook entry files stay at the root; format rules, project policy
and hook setup instructions live in `tools/quality/`.

Host state exposes `phase`, `tick`, `balls`, `input` (`default`, `keys` or
`imu`), `gravity_x/y` (g), `swirl` (rad/s), `shakes`, `imu_samples`,
`center_x/y` (px), `mean_speed` (px/s), `touches` and `state_hash` for
automation. Replay `imu` events carry raw sensor axes like the Board does.

Host needs a C compiler and Pillow, and uses the same C renderer as firmware.
Firmware needs the pinned workspace ESP-IDF and initialized BSP and utils.
The CLI downloads the pinned Engine tools and Registry runtime on demand, and
prepares missing Board Manager code before compiling; no manual `idf.py bmgr`
step is needed. Existing product Board configurations are checked and preserved.
Before using any other Raylib API, check the engine's supported public headers.
