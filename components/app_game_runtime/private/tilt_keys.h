// SPDX-License-Identifier: Apache-2.0
#pragma once
/* Synthesizes accelerometer samples from held keys so the Host simulator,
 * which has no IMU, can tilt, spin and shake the toy. Real IMU samples take
 * over as soon as they arrive. Owned by one runtime instance. */
#include <stdbool.h>
#include "game_config.h"

typedef struct {
    bool held[GAME_ACTION_COUNT];
    bool active;          /* A tilt key was used since the last IMU sample. */
    bool shake_latched;   /* F already handled for the current press. */
    float angle;          /* Gravity direction on screen, rad (pi/2 = down). */
} tilt_keys_t;

typedef struct {
    float ax, ay, az;     /* Specific force, g, screen frame. */
    bool valid;
    bool shake;           /* Emit one extra jolt sample before this one. */
    float shake_ax, shake_ay, shake_az;
} tilt_keys_sample_t;

void tilt_keys_reset(tilt_keys_t *keys);
/** Record a key action; returns true if it is a tilt key handled here. */
bool tilt_keys_action(tilt_keys_t *keys, int code, bool pressed);
/** A real IMU sample arrived: hand control back to the sensor. */
void tilt_keys_imu_seen(tilt_keys_t *keys);
/** Advance by dt seconds; out->valid is false while keys are inactive. */
void tilt_keys_tick(tilt_keys_t *keys, float dt, tilt_keys_sample_t *out);
