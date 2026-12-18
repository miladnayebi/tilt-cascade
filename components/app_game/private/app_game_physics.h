// SPDX-License-Identifier: Apache-2.0
#pragma once
/* Verlet ball world: integration, uniform-grid ball contacts, walls, static
 * pegs and moving circular pushers. Owned by one app_game instance; arrays are
 * allocated once in physics_create and reused every step. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "../include/app_game.h"

enum { PHYSICS_MAX_PEGS = 40 };

typedef struct {
    float x, y;            /* Current centre, px. */
    float prev_x, prev_y;  /* Centre at the previous tick, px, for interpolation. */
    float radius;
    bool active;
    bool was_active;
} physics_pusher_t;

typedef struct {
    float gravity_x, gravity_y;   /* px/s^2 */
    float swirl_rate;             /* rad/s, tangential drive about the centre */
    const physics_pusher_t *pushers;
    uint8_t pusher_count;
} physics_forces_t;

typedef struct {
    void *(*alloc)(size_t bytes, void *context);   /* NULL: malloc */
    void (*release)(void *block, void *context);    /* NULL: free */
    void *context;
} physics_allocator_t;

typedef struct {
    uint16_t count;
    float width, height, radius;
    float *x, *y, *px, *py;
    uint8_t *color;
    uint16_t grid_w, grid_h;
    float cell_size;
    uint16_t *cell_start;   /* grid_w*grid_h + 1 prefix offsets */
    uint16_t *cell_items;   /* ball indices sorted by cell */
    uint16_t *ball_cell;
    app_game_circle_t pegs[PHYSICS_MAX_PEGS];
    uint8_t peg_count;
    float peg_reach_sq;     /* Balls farther than this from the centre skip pegs. */
    physics_allocator_t allocator;
    void *block;            /* Single owned allocation backing the arrays. */
} physics_world_t;

/** Allocate arrays for `count` balls; returns false on allocation failure,
 * leaving *world empty. */
bool physics_create(physics_world_t *world, uint16_t count, float width, float height,
                    const physics_allocator_t *allocator);
void physics_destroy(physics_world_t *world);
/** Place balls in rainbow bands at the top and lay out the pegs. */
void physics_reset(physics_world_t *world);
/** Advance `dt` seconds using fixed substeps. */
void physics_step(physics_world_t *world, const physics_forces_t *forces, float dt);
/** Fling every ball away from gravity with random spread; strength 0.5..1.5. */
void physics_scatter(physics_world_t *world, float strength, float gravity_x, float gravity_y,
                     uint32_t *rng, float dt);
/** Mean ball speed in px/s given the tick length used for the last step. */
float physics_mean_speed(const physics_world_t *world, float dt);
