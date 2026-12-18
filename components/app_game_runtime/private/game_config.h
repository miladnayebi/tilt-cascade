// SPDX-License-Identifier: Apache-2.0
#pragma once

#define GAME_NAME "tilt_cascade"
/* Viewport dimensions in pixels; fixed update frequency in Hz (must match
 * app_game_tick_hz()). */
enum { GAME_WIDTH = 480, GAME_HEIGHT = 480, GAME_TICK_HZ = 30, GAME_MAX_POINTERS = 2 };

/* Engine action codes. 0..2 are level states sent every Host tick
 * (A/D, W/Space); the rest arrive on change. */
enum {
    GAME_ACTION_LEFT = 0,
    GAME_ACTION_RIGHT = 1,
    GAME_ACTION_UP = 2,
    GAME_ACTION_PAUSE = 3,
    GAME_ACTION_RESET = 4,
    GAME_ACTION_DOWN = 5,          /* S */
    GAME_ACTION_SHAKE = 6,         /* F */
    GAME_ACTION_FLAT = 7,          /* Shift: lay the virtual device flat */
    GAME_ACTION_SPIN_CCW = 8,      /* Q */
    GAME_ACTION_SPIN_CW = 9,       /* E */
    GAME_ACTION_COUNT = 10,
};

/* BMI270 sensor axes -> screen axes (+x right, +y down, +z out of screen).
 * screen[i] = SIGN_i * sensor[AXIS_i]. The Board forwards raw sensor axes;
 * the sensor's +x points right and +y toward the top edge. Verified on an
 * ESP-Mosaico board (2026-12-18): right edge down pulls balls right, and held
 * upright they settle at the bottom. */
enum { GAME_IMU_SCREEN_X_AXIS = 0, GAME_IMU_SCREEN_Y_AXIS = 1, GAME_IMU_SCREEN_Z_AXIS = 2 };
#define GAME_IMU_SCREEN_X_SIGN (1.0f)
#define GAME_IMU_SCREEN_Y_SIGN (-1.0f)
#define GAME_IMU_SCREEN_Z_SIGN (1.0f)

/* Keyboard tilt for the Host simulator, which has no accelerometer. */
#define GAME_KEY_TURN_RATE   4.0f    /* rad/s toward the held direction */
#define GAME_KEY_SPIN_RATE   3.0f    /* rad/s with Q/E */
#define GAME_KEY_FLAT_PLANE  0.12f   /* in-plane g while Shift is held */
#define GAME_KEY_SHAKE_G     2.2f    /* synthetic jolt for F */

/* How long the start hint stays on screen, in ticks. */
enum { GAME_HINT_TICKS = 105 };
