// SPDX-License-Identifier: Apache-2.0
#include <math.h>
#include "private/app_game_motion.h"

/* Smoothing per sample; Board samples arrive every ~20 ms, so this is ~70 ms. */
#define MOTION_LOWPASS_ALPHA      0.25f
/* Deviation from the smoothed reading, in g, that counts as a shake. */
#define MOTION_SHAKE_THRESHOLD_G  0.85f
#define MOTION_SHAKE_FULL_G       2.5f
#define MOTION_SHAKE_MIN_STRENGTH 0.5f
#define MOTION_SHAKE_MAX_STRENGTH 1.5f
#define MOTION_SHAKE_COOLDOWN     9U      /* ticks */
/* Swirl only reads the angle when gravity has enough in-plane component. */
#define MOTION_SWIRL_MIN_PLANE_G  0.30f
#define MOTION_SWIRL_SMOOTHING    0.35f
#define MOTION_SWIRL_DECAY        0.80f
#define MOTION_SWIRL_DEADZONE     0.50f   /* rad/s */
#define MOTION_SWIRL_LIMIT        8.0f    /* rad/s */
#define MOTION_PI                 3.14159265f
/* The BMI270 range is +-4 g; anything beyond this is not a real reading.
 * Bounding input keeps every derived force, and so every position, finite. */
#define MOTION_INPUT_LIMIT_G      16.0f

void motion_reset(motion_state_t *motion)
{
    *motion = (motion_state_t) {
        /* Until the first sample, behave as if the device is held upright. */
        .lp_y = -1.0f,
    };
}

static float clampf(float value, float low, float high)
{
    return value < low ? low : (value > high ? high : value);
}

void motion_push_sample(motion_state_t *motion, float ax, float ay, float az)
{
    if (!isfinite(ax) || !isfinite(ay) || !isfinite(az)) {
        return;
    }
    ax = clampf(ax, -MOTION_INPUT_LIMIT_G, MOTION_INPUT_LIMIT_G);
    ay = clampf(ay, -MOTION_INPUT_LIMIT_G, MOTION_INPUT_LIMIT_G);
    az = clampf(az, -MOTION_INPUT_LIMIT_G, MOTION_INPUT_LIMIT_G);
    ++motion->samples;
    if (!motion->has_sample) {
        motion->lp_x = ax;
        motion->lp_y = ay;
        motion->lp_z = az;
        motion->has_sample = true;
        return;
    }
    const float dx = ax - motion->lp_x, dy = ay - motion->lp_y, dz = az - motion->lp_z;
    const float jolt = sqrtf(dx * dx + dy * dy + dz * dz);
    if (jolt > MOTION_SHAKE_THRESHOLD_G && jolt > motion->pending_shake) {
        motion->pending_shake = jolt;
    }
    motion->lp_x += dx * MOTION_LOWPASS_ALPHA;
    motion->lp_y += dy * MOTION_LOWPASS_ALPHA;
    motion->lp_z += dz * MOTION_LOWPASS_ALPHA;
}

static float wrap_angle(float angle)
{
    while (angle > MOTION_PI) {
        angle -= 2.0f * MOTION_PI;
    }
    while (angle < -MOTION_PI) {
        angle += 2.0f * MOTION_PI;
    }
    return angle;
}

static void update_swirl(motion_state_t *motion, float gx, float gy, float dt)
{
    if (sqrtf(gx * gx + gy * gy) < MOTION_SWIRL_MIN_PLANE_G) {
        motion->angle_valid = false;
        motion->swirl_rate *= MOTION_SWIRL_DECAY;
        return;
    }
    const float angle = atan2f(gy, gx);
    if (motion->angle_valid) {
        const float rate = wrap_angle(angle - motion->last_angle) / dt;
        motion->swirl_rate += (rate - motion->swirl_rate) * MOTION_SWIRL_SMOOTHING;
        motion->swirl_rate = clampf(motion->swirl_rate, -MOTION_SWIRL_LIMIT, MOTION_SWIRL_LIMIT);
    }
    motion->last_angle = angle;
    motion->angle_valid = true;
}

static float take_shake(motion_state_t *motion)
{
    const float jolt = motion->pending_shake;
    motion->pending_shake = 0.0f;
    if (motion->cooldown_ticks) {
        --motion->cooldown_ticks;
        return 0.0f;
    }
    if (jolt <= 0.0f) {
        return 0.0f;
    }
    motion->cooldown_ticks = MOTION_SHAKE_COOLDOWN;
    ++motion->shake_count;
    const float span = MOTION_SHAKE_FULL_G - MOTION_SHAKE_THRESHOLD_G;
    const float t = clampf((jolt - MOTION_SHAKE_THRESHOLD_G) / span, 0.0f, 1.0f);
    return MOTION_SHAKE_MIN_STRENGTH + t * (MOTION_SHAKE_MAX_STRENGTH - MOTION_SHAKE_MIN_STRENGTH);
}

void motion_tick(motion_state_t *motion, float dt, motion_output_t *out)
{
    /* Gravity is opposite the measured specific force. */
    const float gx = -motion->lp_x, gy = -motion->lp_y;
    update_swirl(motion, gx, gy, dt);
    out->gravity_x = gx;
    out->gravity_y = gy;
    out->swirl_rate = fabsf(motion->swirl_rate) < MOTION_SWIRL_DEADZONE ? 0.0f : motion->swirl_rate;
    out->shake_strength = take_shake(motion);
}
