# app_game

Owns the ball world and its motion rules. It is pure C with no Engine, RTOS,
display or other application dependency; the private instance is defined only in
`app_game.c`, and `include/app_game.h` exports an opaque handle, value snapshots
and borrowed read-only views for drawing.

| File | Responsibility |
| --- | --- |
| `app_game.c` | Lifecycle, input entry points, tick orchestration, snapshots. |
| `app_game_motion.c` | Accelerometer filtering: gravity, swirl rate, shake impulses. |
| `app_game_physics.c` | Verlet balls, uniform-grid contacts, walls, pegs, pushers. |

```c
app_game_handle_t game = NULL;
const app_game_config_t config = {480, 480, 0, 0}; /* px, default balls and seed */
if (app_game_create(&config, &game) == APP_GAME_OK) {
    app_game_push_accel(game, 0.0f, -1.0f, 0.0f); /* upright, screen frame, g */
    app_game_set_pointer(game, 0, 240, 400, true);
    app_game_update(game);                         /* one 1/30 s tick */
    app_game_ball_view_t balls = app_game_balls(game);
    (void)balls;
    app_game_destroy(&game);
}
```

Units and conventions: positions in pixels, screen +x right and +y down.
`app_game_push_accel` takes the accelerometer's specific force (what the sensor
reports, the opposite of gravity) already mapped to screen axes, in g; samples
may arrive at any rate and the latest smoothed value is used each tick. Until
the first sample the model behaves as if held upright. A jolt above 0.85 g from
the smoothed reading triggers one scatter, then a 9-tick cooldown. Swirl is the
filtered rotation rate of in-plane gravity (needs > 0.3 g in plane), 0.5 rad/s
dead zone. Ticks are fixed at `app_game_tick_hz()` (30 Hz) with 5 substeps and
2 solver iterations; ball speed is capped below one diameter per substep.

Ownership: the creator owns the handle and serializes every call on one loop.
Create allocates the small instance with `malloc` and one block for the ball
arrays and contact grid, sized from `ball_count` (0 selects 600, max 1500) and
the viewport (64..1024 px), through the optional `alloc`/`release` pair in the
config (both or neither; the device adapter uses internal RAM because the block
is above the PSRAM malloc threshold and is accessed randomly). Nothing else
allocates. Contacts use one uniform grid per substep and test each cell against
its forward half-neighbourhood; balls outside the peg field skip peg tests. Destroy frees it and clears the handle. Ball views and peg
pointers are borrowed and valid until the next update, reset or destroy. NULL
handles are harmless no-ops as documented in the header. Shake scatter uses a
seeded xorshift generator, so Host replays are deterministic.
