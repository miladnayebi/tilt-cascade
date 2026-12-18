// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Opaque model owned by one loop; no concurrent or ISR access.
 * Lifecycle and timing contracts: ../README.md. */
typedef struct app_game *app_game_handle_t;

typedef enum {
    APP_GAME_OK = 0,
    APP_GAME_INVALID_ARGUMENT,
    APP_GAME_NO_MEMORY,
} app_game_err_t;

enum {
    APP_GAME_DEFAULT_BALLS = 600,   /**< Ball count used when config asks for 0. */
    APP_GAME_MAX_BALLS = 1500,      /**< Upper bound accepted by app_game_create. */
    APP_GAME_MAX_POINTERS = 2,      /**< Simultaneous touch pushers. */
    APP_GAME_COLOR_BANDS = 48,      /**< Range of app_game_ball_view_t.color values. */
};

typedef struct {
    uint16_t width;       /**< Viewport width in pixels, 64..1024. */
    uint16_t height;      /**< Viewport height in pixels, 64..1024. */
    uint16_t ball_count;  /**< 0 selects APP_GAME_DEFAULT_BALLS; max APP_GAME_MAX_BALLS. */
    uint32_t seed;        /**< Deterministic shake scatter seed; 0 selects a fixed default. */
    /** Optional allocator for the ball arrays (~44 bytes/ball plus the contact grid),
     * e.g. to keep them in fast internal RAM. NULL uses malloc/free. */
    void *(*alloc)(size_t bytes, void *context);
    void (*release)(void *block, void *context);
    void *alloc_context;
} app_game_config_t;

typedef struct {
    uint32_t tick;          /**< Update count, wraps modulo 2^32; not milliseconds. */
    bool paused;
    uint16_t ball_count;
    float gravity_x;        /**< In-plane gravity, g units, screen +x right. */
    float gravity_y;        /**< In-plane gravity, g units, screen +y down. */
    float swirl_rate;       /**< Filtered gravity rotation, rad/s, + is clockwise on screen. */
    uint32_t shake_count;   /**< Number of scatter impulses since reset. */
    uint32_t motion_samples;/**< Accelerometer samples since reset. */
    float center_x;         /**< Mean ball position in pixels. */
    float center_y;
    float mean_speed;       /**< Mean ball speed in pixels/second. */
    uint8_t pointers_down;  /**< Active touch pushers, 0..APP_GAME_MAX_POINTERS. */
} app_game_snapshot_t;

/** Borrowed read-only ball arrays; valid until the next update/reset/destroy. */
typedef struct {
    const float *x;        /**< Centre x in pixels, count entries. */
    const float *y;        /**< Centre y in pixels, count entries. */
    const uint8_t *color;  /**< Colour band 0..APP_GAME_COLOR_BANDS-1, count entries. */
    uint16_t count;
    float radius;          /**< Ball radius in pixels. */
} app_game_ball_view_t;

typedef struct {
    float x;       /**< Centre in pixels. */
    float y;
    float radius;  /**< Pixels. */
} app_game_circle_t;

/** Copy config and create a caller-owned model; arguments must be non-NULL.
 * Clears *out_handle on failure. Returns APP_GAME_OK,
 * APP_GAME_INVALID_ARGUMENT or APP_GAME_NO_MEMORY. */
app_game_err_t app_game_create(const app_game_config_t *config, app_game_handle_t *out_handle);

/** Free the model and clear the handle; borrowed views become invalid.
 * NULL pointer/handle is a no-op. */
void app_game_destroy(app_game_handle_t *handle);

/** Restore the initial ball layout, motion filters, pointers and counters;
 * keep viewport and pause state. NULL is a no-op. */
void app_game_reset(app_game_handle_t handle);
/** Change pause state. NULL is a no-op. Pausing stops physics, not input. */
void app_game_set_paused(app_game_handle_t handle, bool paused);
bool app_game_is_paused(app_game_handle_t handle);

/** Set touch pusher `track` (0..APP_GAME_MAX_POINTERS-1) in pixels; out-of-range
 * tracks and NULL handles are ignored. Coordinates are clamped to the viewport. */
void app_game_set_pointer(app_game_handle_t handle, uint8_t track, int32_t x, int32_t y,
                          bool pressed);

/** Feed one accelerometer sample already mapped to screen axes, in g:
 * +x right, +y down, +z out of the screen. Like any accelerometer it reports
 * specific force, so a device held upright reads (0, -1, 0). Non-finite samples
 * and NULL handles are ignored. Samples may arrive at any rate. */
void app_game_push_accel(app_game_handle_t handle, float ax_g, float ay_g, float az_g);

/** Advance one fixed tick of 1/tick_hz seconds unless paused (tick_hz from
 * app_game_tick_hz). NULL is a no-op; no rendering or hardware access. */
void app_game_update(app_game_handle_t handle);
/** Fixed update frequency the physics constants are tuned for, in Hz. */
uint16_t app_game_tick_hz(void);

/** Update count since reset (cheap; app_game_read also computes statistics). */
uint32_t app_game_tick_count(app_game_handle_t handle);
/** Return a value snapshot, including O(ball count) statistics; NULL returns zeros. */
app_game_snapshot_t app_game_read(app_game_handle_t handle);
/** Borrow ball arrays for drawing; NULL returns an empty view. */
app_game_ball_view_t app_game_balls(app_game_handle_t handle);
/** Borrow the static pegs; *count receives their number (0 for NULL handle). */
const app_game_circle_t *app_game_pegs(app_game_handle_t handle, size_t *count);
/** Return active touch pusher `track` in *out; false if inactive or invalid. */
bool app_game_pointer(app_game_handle_t handle, uint8_t track, app_game_circle_t *out);

#ifdef __cplusplus
}
#endif
