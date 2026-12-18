// SPDX-License-Identifier: Apache-2.0
#include <math.h>
#include <stdlib.h>
#include "include/app_game.h"
#include "private/app_game_motion.h"
#include "private/app_game_physics.h"

#define TICK_HZ               30U
#define GRAVITY_PX_PER_G      1100.0f  /* px/s^2 for 1 g in the screen plane */
#define POINTER_RADIUS_PX     34.0f
#define DEFAULT_SEED          0x7a17ca5cU
#define VIEWPORT_MIN_PX       64U
#define VIEWPORT_MAX_PX       1024U

struct app_game {
    app_game_config_t config;
    physics_world_t world;
    motion_state_t motion;
    motion_output_t last_motion;
    physics_pusher_t pushers[APP_GAME_MAX_POINTERS];
    uint32_t tick;
    uint32_t rng;
    bool paused;
};

static void reset_state(app_game_handle_t game)
{
    physics_reset(&game->world);
    motion_reset(&game->motion);
    game->last_motion = (motion_output_t) {
        .gravity_y = 1.0f
    };
    for (int i = 0; i < APP_GAME_MAX_POINTERS; ++i) {
        game->pushers[i] = (physics_pusher_t) {
            .radius = POINTER_RADIUS_PX
        };
    }
    game->tick = 0;
    game->rng = game->config.seed;
}

app_game_err_t app_game_create(const app_game_config_t *config, app_game_handle_t *ret_handle)
{
    if (!ret_handle) {
        return APP_GAME_INVALID_ARGUMENT;
    }
    *ret_handle = NULL;
    if (!config || config->width < VIEWPORT_MIN_PX || config->height < VIEWPORT_MIN_PX ||
            config->width > VIEWPORT_MAX_PX || config->height > VIEWPORT_MAX_PX ||
            config->ball_count > APP_GAME_MAX_BALLS ||
            (config->alloc == NULL) != (config->release == NULL)) {
        return APP_GAME_INVALID_ARGUMENT;
    }
    app_game_handle_t game = calloc(1, sizeof(*game));
    if (!game) {
        return APP_GAME_NO_MEMORY;
    }
    game->config = *config;
    if (!game->config.ball_count) {
        game->config.ball_count = APP_GAME_DEFAULT_BALLS;
    }
    if (!game->config.seed) {
        game->config.seed = DEFAULT_SEED;
    }
    const physics_allocator_t allocator = {
        game->config.alloc, game->config.release, game->config.alloc_context
    };
    if (!physics_create(&game->world, game->config.ball_count, game->config.width,
                        game->config.height, &allocator)) {
        free(game);
        return APP_GAME_NO_MEMORY;
    }
    reset_state(game);
    *ret_handle = game;
    return APP_GAME_OK;
}

void app_game_destroy(app_game_handle_t *handle)
{
    if (handle && *handle) {
        physics_destroy(&(*handle)->world);
        free(*handle);
        *handle = NULL;
    }
}

void app_game_reset(app_game_handle_t game)
{
    if (game) {
        reset_state(game);
    }
}

void app_game_set_paused(app_game_handle_t game, bool paused)
{
    if (game) {
        game->paused = paused;
    }
}

bool app_game_is_paused(app_game_handle_t game)
{
    return game && game->paused;
}

void app_game_set_pointer(app_game_handle_t game, uint8_t track, int32_t x, int32_t y, bool pressed)
{
    if (!game || track >= APP_GAME_MAX_POINTERS) {
        return;
    }
    physics_pusher_t *pusher = &game->pushers[track];
    const int32_t max_x = game->config.width - 1, max_y = game->config.height - 1;
    pusher->x = (float)(x < 0 ? 0 : (x > max_x ? max_x : x));
    pusher->y = (float)(y < 0 ? 0 : (y > max_y ? max_y : y));
    pusher->active = pressed;
}

void app_game_push_accel(app_game_handle_t game, float ax_g, float ay_g, float az_g)
{
    if (game) {
        motion_push_sample(&game->motion, ax_g, ay_g, az_g);
    }
}

uint16_t app_game_tick_hz(void)
{
    return TICK_HZ;
}

void app_game_update(app_game_handle_t game)
{
    if (!game || game->paused) {
        return;
    }
    const float dt = 1.0f / TICK_HZ;
    motion_tick(&game->motion, dt, &game->last_motion);
    const motion_output_t *m = &game->last_motion;
    if (m->shake_strength > 0.0f) {
        physics_scatter(&game->world, m->shake_strength, m->gravity_x, m->gravity_y, &game->rng, dt);
    }
    const physics_forces_t forces = {
        .gravity_x = m->gravity_x * GRAVITY_PX_PER_G,
        .gravity_y = m->gravity_y * GRAVITY_PX_PER_G,
        .swirl_rate = m->swirl_rate,
        .pushers = game->pushers,
        .pusher_count = APP_GAME_MAX_POINTERS,
    };
    physics_step(&game->world, &forces, dt);
    for (int i = 0; i < APP_GAME_MAX_POINTERS; ++i) {
        physics_pusher_t *pusher = &game->pushers[i];
        pusher->prev_x = pusher->x;
        pusher->prev_y = pusher->y;
        pusher->was_active = pusher->active;
    }
    ++game->tick;
}

uint32_t app_game_tick_count(app_game_handle_t game)
{
    return game ? game->tick : 0U;
}

app_game_snapshot_t app_game_read(app_game_handle_t game)
{
    app_game_snapshot_t snapshot = {0};
    if (!game) {
        return snapshot;
    }
    const physics_world_t *world = &game->world;
    float sum_x = 0.0f, sum_y = 0.0f;
    for (uint16_t i = 0; i < world->count; ++i) {
        sum_x += world->x[i];
        sum_y += world->y[i];
    }
    uint8_t down = 0;
    for (int i = 0; i < APP_GAME_MAX_POINTERS; ++i) {
        down += game->pushers[i].active ? 1U : 0U;
    }
    snapshot.tick = game->tick;
    snapshot.paused = game->paused;
    snapshot.ball_count = world->count;
    snapshot.gravity_x = game->last_motion.gravity_x;
    snapshot.gravity_y = game->last_motion.gravity_y;
    snapshot.swirl_rate = game->last_motion.swirl_rate;
    snapshot.shake_count = game->motion.shake_count;
    snapshot.motion_samples = game->motion.samples;
    snapshot.center_x = world->count ? sum_x / world->count : 0.0f;
    snapshot.center_y = world->count ? sum_y / world->count : 0.0f;
    snapshot.mean_speed = physics_mean_speed(world, 1.0f / TICK_HZ);
    snapshot.pointers_down = down;
    return snapshot;
}

app_game_ball_view_t app_game_balls(app_game_handle_t game)
{
    if (!game) {
        return (app_game_ball_view_t) {
            0
        };
    }
    return (app_game_ball_view_t) {
        game->world.x, game->world.y, game->world.color, game->world.count, game->world.radius
    };
}

const app_game_circle_t *app_game_pegs(app_game_handle_t game, size_t *count)
{
    if (count) {
        *count = game ? game->world.peg_count : 0U;
    }
    return game ? game->world.pegs : NULL;
}

bool app_game_pointer(app_game_handle_t game, uint8_t track, app_game_circle_t *out)
{
    if (!game || !out || track >= APP_GAME_MAX_POINTERS || !game->pushers[track].active) {
        return false;
    }
    *out = (app_game_circle_t) {
        game->pushers[track].x, game->pushers[track].y, game->pushers[track].radius
    };
    return true;
}
