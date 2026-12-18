// SPDX-License-Identifier: Apache-2.0
#include <math.h>
#include "private/tilt_keys.h"

#define TILT_PI 3.14159265f

void tilt_keys_reset(tilt_keys_t *keys)
{
    *keys = (tilt_keys_t) {
        .angle = TILT_PI * 0.5f
    };
}

static bool is_tilt_code(int code)
{
    return code == GAME_ACTION_LEFT || code == GAME_ACTION_RIGHT || code == GAME_ACTION_UP ||
           code == GAME_ACTION_DOWN || code == GAME_ACTION_SHAKE || code == GAME_ACTION_FLAT ||
           code == GAME_ACTION_SPIN_CCW || code == GAME_ACTION_SPIN_CW;
}

bool tilt_keys_action(tilt_keys_t *keys, int code, bool pressed)
{
    if (!is_tilt_code(code)) {
        return false;
    }
    keys->held[code] = pressed;
    if (pressed) {
        keys->active = true;
    }
    if (code == GAME_ACTION_SHAKE && !pressed) {
        keys->shake_latched = false;
    }
    return true;
}

void tilt_keys_imu_seen(tilt_keys_t *keys)
{
    keys->active = false;
}

static float wrap(float angle)
{
    while (angle > TILT_PI) {
        angle -= 2.0f * TILT_PI;
    }
    while (angle < -TILT_PI) {
        angle += 2.0f * TILT_PI;
    }
    return angle;
}

static void steer(tilt_keys_t *keys, float dt)
{
    const float dx = (keys->held[GAME_ACTION_RIGHT] ? 1.0f : 0.0f) -
                     (keys->held[GAME_ACTION_LEFT] ? 1.0f : 0.0f);
    const float dy = (keys->held[GAME_ACTION_DOWN] ? 1.0f : 0.0f) -
                     (keys->held[GAME_ACTION_UP] ? 1.0f : 0.0f);
    if (dx != 0.0f || dy != 0.0f) {
        const float delta = wrap(atan2f(dy, dx) - keys->angle);
        const float step = GAME_KEY_TURN_RATE * dt;
        keys->angle += fabsf(delta) <= step ? delta : (delta > 0.0f ? step : -step);
    }
    if (keys->held[GAME_ACTION_SPIN_CW]) {
        keys->angle += GAME_KEY_SPIN_RATE * dt;
    }
    if (keys->held[GAME_ACTION_SPIN_CCW]) {
        keys->angle -= GAME_KEY_SPIN_RATE * dt;
    }
    keys->angle = wrap(keys->angle);
}

void tilt_keys_tick(tilt_keys_t *keys, float dt, tilt_keys_sample_t *out)
{
    *out = (tilt_keys_sample_t) {
        0
    };
    if (!keys->active) {
        return;
    }
    steer(keys, dt);
    const float plane = keys->held[GAME_ACTION_FLAT] ? GAME_KEY_FLAT_PLANE : 1.0f;
    const float gx = cosf(keys->angle) * plane, gy = sinf(keys->angle) * plane;
    /* An accelerometer reads the opposite of gravity. */
    out->ax = -gx;
    out->ay = -gy;
    out->az = sqrtf(fmaxf(0.0f, 1.0f - plane * plane));
    out->valid = true;
    if (keys->held[GAME_ACTION_SHAKE] && !keys->shake_latched) {
        keys->shake_latched = true;
        out->shake = true;
        out->shake_ax = out->ax + cosf(keys->angle) * GAME_KEY_SHAKE_G;
        out->shake_ay = out->ay + sinf(keys->angle) * GAME_KEY_SHAKE_G;
        out->shake_az = out->az;
    }
}
