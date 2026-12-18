// SPDX-License-Identifier: Apache-2.0
#pragma once
/* Turns raw screen-frame accelerometer samples into the three motion cues the
 * toy uses: in-plane gravity, a swirl rate derived from how fast gravity turns
 * (the Board exposes no gyro samples), and discrete shake impulses. Pure C,
 * owned by one app_game instance, no allocation. */
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    float lp_x, lp_y, lp_z;   /* Low-passed specific force, g. */
    float last_angle;         /* Previous in-plane gravity angle, rad. */
    bool angle_valid;
    bool has_sample;
    float swirl_rate;         /* Filtered rad/s. */
    float pending_shake;      /* Strongest jolt since last tick, g; 0 if none. */
    uint32_t cooldown_ticks;
    uint32_t shake_count;
    uint32_t samples;
} motion_state_t;

typedef struct {
    float gravity_x;      /* g, screen frame. */
    float gravity_y;
    float swirl_rate;     /* rad/s after dead zone; 0 when idle. */
    float shake_strength; /* 0 when no impulse this tick, else 0.5..1.5. */
} motion_output_t;

void motion_reset(motion_state_t *motion);
void motion_push_sample(motion_state_t *motion, float ax, float ay, float az);
void motion_tick(motion_state_t *motion, float dt, motion_output_t *out);
