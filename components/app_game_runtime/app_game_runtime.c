// SPDX-License-Identifier: Apache-2.0
#include <math.h>
#include <stdio.h>
#include "include/app_game_runtime.h"
/* Engine Host accepts source lists, not component include paths. Reference only
 * the model's public header so these translation units work on both targets. */
#include "../app_game/include/app_game.h"
#include "private/game_config.h"
#include "private/tilt_keys.h"
#include "raylib_lite_raylib.h"
#if defined(RAYLIB_LITE_GAME_NATIVE)
#include "esp_heap_caps.h"
#endif

#define BALL_SATURATION 0.80f
#define BALL_VALUE      1.00f
#define BALL_HIGHLIGHT_SATURATION 0.25f

typedef struct {
    app_game_handle_t game;
    tilt_keys_t keys;
    Color palette[APP_GAME_COLOR_BANDS];
    Color highlight[APP_GAME_COLOR_BANDS];
    bool imu_seen;
} runtime_state_t;

static const Color BACKGROUND = {8, 10, 22, 255};
static const Color PEG_BODY = {62, 70, 104, 255};
static const Color PEG_SHINE = {150, 160, 200, 255};
static const Color POINTER_RING = {255, 255, 255, 90};

static Color hsv_color(float hue_deg, float s, float v)
{
    const float c = v * s;
    const float h = fmodf(hue_deg, 360.0f) / 60.0f;
    const float x = c * (1.0f - fabsf(fmodf(h, 2.0f) - 1.0f));
    float r = 0, g = 0, b = 0;
    switch ((int)h) {
    case 0: r = c; g = x; break;
    case 1: r = x; g = c; break;
    case 2: g = c; b = x; break;
    case 3: g = x; b = c; break;
    case 4: r = x; b = c; break;
    default: r = c; b = x; break;
    }
    const float m = v - c;
    return (Color) {
        (unsigned char)((r + m) * 255.0f), (unsigned char)((g + m) * 255.0f),
        (unsigned char)((b + m) * 255.0f), 255
    };
}

static void build_palette(runtime_state_t *state)
{
    /* Red at the top band through violet at the bottom (300 deg, not a full loop,
     * so the first and last bands stay distinguishable). */
    for (int i = 0; i < APP_GAME_COLOR_BANDS; ++i) {
        const float hue = 300.0f * i / (APP_GAME_COLOR_BANDS - 1);
        state->palette[i] = hsv_color(hue, BALL_SATURATION, BALL_VALUE);
        state->highlight[i] = hsv_color(hue, BALL_HIGHLIGHT_SATURATION, BALL_VALUE);
    }
}

#if defined(RAYLIB_LITE_GAME_NATIVE)
/* The physics arrays (~40 KB) exceed the PSRAM malloc threshold, but they are
 * read randomly hundreds of thousands of times per tick: keep them internal. */
static void *alloc_fast(size_t bytes, void *context)
{
    (void)context;
    void *block = heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    return block ? block : heap_caps_malloc(bytes, MALLOC_CAP_8BIT);
}

static void release_fast(void *block, void *context)
{
    (void)context;
    heap_caps_free(block);
}
#endif

static int initialize(void *value, const char *asset_root)
{
    (void)asset_root;
    runtime_state_t *state = value;
    if (app_game_tick_hz() != GAME_TICK_HZ) {
        return -1;
    }
    const app_game_config_t config = {
        .width = GAME_WIDTH,
        .height = GAME_HEIGHT,
#if defined(RAYLIB_LITE_GAME_NATIVE)
        .alloc = alloc_fast,
        .release = release_fast,
#endif
    };
    if (app_game_create(&config, &state->game) != APP_GAME_OK) {
        return -1;
    }
    tilt_keys_reset(&state->keys);
    build_palette(state);
    InitWindow(GAME_WIDTH, GAME_HEIGHT, GAME_NAME);
    SetTargetFPS(GAME_TICK_HZ);
    return 0;
}

static void shutdown(void *value)
{
    runtime_state_t *state = value;
    app_game_destroy(&state->game);
}

static float sensor_axis(const raylib_lite_game_input_v1_t *event, int axis)
{
    return axis == 0 ? event->value_x : (axis == 1 ? event->value_y : event->value_z);
}

static void handle_imu(runtime_state_t *state, const raylib_lite_game_input_v1_t *event)
{
    state->imu_seen = true;
    tilt_keys_imu_seen(&state->keys);
    app_game_push_accel(state->game,
                        GAME_IMU_SCREEN_X_SIGN * sensor_axis(event, GAME_IMU_SCREEN_X_AXIS),
                        GAME_IMU_SCREEN_Y_SIGN * sensor_axis(event, GAME_IMU_SCREEN_Y_AXIS),
                        GAME_IMU_SCREEN_Z_SIGN * sensor_axis(event, GAME_IMU_SCREEN_Z_AXIS));
}

static void handle_action(runtime_state_t *state, int code, bool pressed)
{
    if (tilt_keys_action(&state->keys, code, pressed) || !pressed) {
        return;
    }
    if (code == GAME_ACTION_RESET) {
        app_game_reset(state->game);
        tilt_keys_reset(&state->keys);
    } else if (code == GAME_ACTION_PAUSE) {
        app_game_set_paused(state->game, !app_game_is_paused(state->game));
    }
}

static void input(void *value, const raylib_lite_game_input_v1_t *event)
{
    runtime_state_t *state = value;
    if (!event) {
        return;
    }
    switch (event->type) {
    case RAYLIB_LITE_GAME_INPUT_POINTER:
        if (event->track_id >= 0 && event->track_id < GAME_MAX_POINTERS) {
            app_game_set_pointer(state->game, (uint8_t)event->track_id, event->x, event->y,
                                 event->pressed);
        }
        break;
    case RAYLIB_LITE_GAME_INPUT_IMU:
        handle_imu(state, event);
        break;
    case RAYLIB_LITE_GAME_INPUT_ACTION:
        handle_action(state, event->code, event->pressed);
        break;
    case RAYLIB_LITE_GAME_INPUT_CONTROL:
        if (event->code == RAYLIB_LITE_GAME_CONTROL_PAUSE) {
            app_game_set_paused(state->game, true);
        } else if (event->code == RAYLIB_LITE_GAME_CONTROL_RESUME) {
            app_game_set_paused(state->game, false);
        } else if (event->code == RAYLIB_LITE_GAME_CONTROL_RESET) {
            app_game_reset(state->game);
            tilt_keys_reset(&state->keys);
        }
        break;
    default:
        break;
    }
}

static void update(void *value)
{
    runtime_state_t *state = value;
    if (!app_game_is_paused(state->game)) {
        tilt_keys_sample_t sample;
        tilt_keys_tick(&state->keys, 1.0f / GAME_TICK_HZ, &sample);
        if (sample.shake) {
            app_game_push_accel(state->game, sample.shake_ax, sample.shake_ay, sample.shake_az);
        }
        if (sample.valid) {
            app_game_push_accel(state->game, sample.ax, sample.ay, sample.az);
        }
    }
    app_game_update(state->game);
}

static void draw_pegs(app_game_handle_t game)
{
    size_t count = 0;
    const app_game_circle_t *pegs = app_game_pegs(game, &count);
    for (size_t i = 0; i < count; ++i) {
        DrawCircleV((Vector2) {
            pegs[i].x, pegs[i].y
        }, pegs[i].radius, PEG_BODY);
        DrawCircleV((Vector2) {
            pegs[i].x - 1.5f, pegs[i].y - 1.5f
        }, pegs[i].radius * 0.4f, PEG_SHINE);
    }
}

static void draw_balls(const runtime_state_t *state)
{
    /* At 6 px a rasterized circle reads as a "+"; two overlapping rectangles
     * give a rounded disc, plus one highlight pixel for a glossy ball. */
    const app_game_ball_view_t balls = app_game_balls(state->game);
    const int r = (int)lrintf(balls.radius);
    const int d = 2 * r;
    for (uint16_t i = 0; i < balls.count; ++i) {
        const int x = (int)lrintf(balls.x[i]) - r, y = (int)lrintf(balls.y[i]) - r;
        const uint8_t band = balls.color[i];
        DrawRectangle(x, y + 1, d, d - 2, state->palette[band]);
        DrawRectangle(x + 1, y, d - 2, d, state->palette[band]);
        DrawPixel(x + r - 1, y + 1, state->highlight[band]);
    }
}

static void draw_overlay(const runtime_state_t *state, uint32_t tick, bool paused)
{
    for (uint8_t track = 0; track < GAME_MAX_POINTERS; ++track) {
        app_game_circle_t ring;
        if (app_game_pointer(state->game, track, &ring)) {
            DrawCircleLinesV((Vector2) {
                ring.x, ring.y
            }, ring.radius, POINTER_RING);
        }
    }
    if (tick < GAME_HINT_TICKS) {
        const float fade = 1.0f - (float)tick / GAME_HINT_TICKS;
        const char *hint = state->imu_seen ? "TILT  SHAKE  TOUCH" : "TILT  SHAKE  TOUCH  (WASD Q/E F)";
        const int size = 18;
        DrawText(hint, (GAME_WIDTH - MeasureText(hint, size)) / 2, GAME_HEIGHT / 2 - 160, size,
                 Fade(RAYWHITE, fade));
    }
    if (paused) {
        const int size = 28;
        DrawText("PAUSED", (GAME_WIDTH - MeasureText("PAUSED", size)) / 2, GAME_HEIGHT / 2 - 14,
                 size, RAYWHITE);
    }
}

static int render(void *value)
{
    runtime_state_t *state = value;
    if (!state->game) {
        return -1;
    }
    BeginDrawing();
    if (!raylib_lite_raylib_frame_available()) {
        EndDrawing();
        return -1;
    }
    ClearBackground(BACKGROUND);
    draw_pegs(state->game);
    draw_balls(state);
    draw_overlay(state, app_game_tick_count(state->game), app_game_is_paused(state->game));
    EndDrawing();
    return 0;
}

static uint32_t mix_float(uint32_t hash, float value)
{
    return hash * 31U + (uint32_t)(int32_t)lrintf(value * 100.0f);
}

static uint32_t state_hash(const void *value)
{
    const app_game_snapshot_t s = app_game_read(((const runtime_state_t *)value)->game);
    uint32_t hash = s.tick;
    hash = hash * 31U + s.paused;
    hash = hash * 31U + s.shake_count;
    hash = mix_float(hash, s.center_x);
    hash = mix_float(hash, s.center_y);
    return mix_float(hash, s.mean_speed);
}

static int state_json(const void *value, char *output, size_t capacity)
{
    if (!output || !capacity) {
        return -1;
    }
    const runtime_state_t *state = value;
    const app_game_snapshot_t s = app_game_read(state->game);
    const char *source = state->keys.active ? "keys" : (state->imu_seen ? "imu" : "default");
    int size = snprintf(output, capacity,
                        "{\"phase\":\"%s\",\"tick\":%lu,\"balls\":%u,\"input\":\"%s\","
                        "\"gravity_x\":%.2f,\"gravity_y\":%.2f,\"swirl\":%.2f,\"shakes\":%lu,"
                        "\"imu_samples\":%lu,\"center_x\":%.1f,\"center_y\":%.1f,"
                        "\"mean_speed\":%.1f,\"touches\":%u,\"state_hash\":\"%08lx\"}",
                        s.paused ? "paused" : "running", (unsigned long)s.tick,
                        (unsigned)s.ball_count, source, s.gravity_x, s.gravity_y, s.swirl_rate,
                        (unsigned long)s.shake_count, (unsigned long)s.motion_samples,
                        s.center_x, s.center_y, s.mean_speed, (unsigned)s.pointers_down,
                        (unsigned long)state_hash(value));
    return size < 0 || (size_t)size >= capacity ? -1 : size;
}

static const raylib_lite_game_module_v1_t s_module = {
    .descriptor = {
        RAYLIB_LITE_GAME_MODULE_ABI_V1, GAME_NAME, "Tilt Cascade",
        GAME_WIDTH, GAME_HEIGHT, GAME_TICK_HZ, GAME_MAX_POINTERS
    },
    .state_size = sizeof(runtime_state_t),
    .initialize = initialize, .shutdown = shutdown, .input = input,
    .update = update, .render = render,
    .state_hash = state_hash, .state_json = state_json,
};

const raylib_lite_game_module_v1_t *app_game_runtime_module(void)
{
    return &s_module;
}
