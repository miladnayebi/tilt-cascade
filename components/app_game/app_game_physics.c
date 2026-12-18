// SPDX-License-Identifier: Apache-2.0
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "private/app_game_physics.h"

#define BALL_RADIUS_PX        3.0f    /* 6 px balls */
#define SUBSTEPS              5
#define SOLVER_ITERATIONS     2
#define VELOCITY_RETAIN       0.999f  /* per substep air drag */
#define WALL_BOUNCE           0.35f
#define MAX_STEP_PX           5.5f    /* per substep, < ball diameter: no tunnelling */
#define SWIRL_GAIN            0.35f   /* tangential px/s^2 per (rad/s * px) */
#define SCATTER_SPEED_PX_S    760.0f
#define SCATTER_SPREAD_RAD    1.3f
#define PEG_RADIUS_PX         5.0f
#define PEG_SPACING_PX        54.0f
#define PEG_FIELD_RADIUS_PX   138.0f
#define BAND_COUNT            APP_GAME_COLOR_BANDS

static size_t align8(size_t value)
{
    return (value + 7U) & ~(size_t)7U;
}

bool physics_create(physics_world_t *world, uint16_t count, float width, float height,
                    const physics_allocator_t *allocator)
{
    memset(world, 0, sizeof(*world));
    const float cell = 2.0f * BALL_RADIUS_PX;
    const uint16_t grid_w = (uint16_t)ceilf(width / cell);
    const uint16_t grid_h = (uint16_t)ceilf(height / cell);
    const size_t cells = (size_t)grid_w * grid_h;
    if (!count || cells >= UINT16_MAX) {
        return false;   /* Cell indices are stored as uint16_t. */
    }
    const size_t floats = align8(sizeof(float) * count);
    const size_t start = align8(sizeof(uint16_t) * (cells + 1U));
    const size_t items = align8(sizeof(uint16_t) * count);
    const size_t colors = align8(count);
    const size_t bytes = floats * 4U + start + items * 2U + colors;
    uint8_t *block = allocator->alloc ? allocator->alloc(bytes, allocator->context) : malloc(bytes);
    if (!block) {
        return false;
    }
    memset(block, 0, bytes);
    world->allocator = *allocator;
    uint8_t *cursor = block;
    world->x = (float *)cursor;
    cursor += floats;
    world->y = (float *)cursor;
    cursor += floats;
    world->px = (float *)cursor;
    cursor += floats;
    world->py = (float *)cursor;
    cursor += floats;
    world->cell_start = (uint16_t *)cursor;
    cursor += start;
    world->cell_items = (uint16_t *)cursor;
    cursor += items;
    world->ball_cell = (uint16_t *)cursor;
    cursor += items;
    world->color = cursor;
    world->block = block;
    world->count = count;
    world->width = width;
    world->height = height;
    world->radius = BALL_RADIUS_PX;
    world->cell_size = cell;
    world->grid_w = grid_w;
    world->grid_h = grid_h;
    return true;
}

void physics_destroy(physics_world_t *world)
{
    if (world->block && world->allocator.release) {
        world->allocator.release(world->block, world->allocator.context);
    } else {
        free(world->block);
    }
    memset(world, 0, sizeof(*world));
}

static void layout_pegs(physics_world_t *world)
{
    /* Hexagonal field of pegs around the centre: symmetric, so the cascade
     * looks good whichever way the device is tilted. */
    const float cx = world->width * 0.5f, cy = world->height * 0.5f;
    const float row_h = PEG_SPACING_PX * 0.8660254f;
    const int rows = (int)(PEG_FIELD_RADIUS_PX / row_h);
    world->peg_count = 0;
    const float reach = PEG_FIELD_RADIUS_PX + PEG_RADIUS_PX + world->radius + 1.0f;
    world->peg_reach_sq = reach * reach;
    for (int row = -rows; row <= rows; ++row) {
        const float offset = (row & 1) ? PEG_SPACING_PX * 0.5f : 0.0f;
        for (int col = -4; col <= 4; ++col) {
            const float x = cx + col * PEG_SPACING_PX + offset;
            const float y = cy + row * row_h;
            const float dx = x - cx, dy = y - cy;
            if (dx * dx + dy * dy > PEG_FIELD_RADIUS_PX * PEG_FIELD_RADIUS_PX ||
                    world->peg_count >= PHYSICS_MAX_PEGS) {
                continue;
            }
            world->pegs[world->peg_count++] = (app_game_circle_t) {
                x, y, PEG_RADIUS_PX
            };
        }
    }
}

void physics_reset(physics_world_t *world)
{
    layout_pegs(world);
    /* Hex-packed sheet along the top edge; colour bands follow fill order so
     * the rainbow mixes visibly as balls cascade through the pegs. */
    const float r = world->radius;
    const float spacing = 2.0f * r + 0.4f;
    const int per_row = (int)((world->width - 2.0f * r) / spacing);
    for (uint16_t i = 0; i < world->count; ++i) {
        const int row = i / per_row, col = i % per_row;
        const float x = r + col * spacing + ((row & 1) ? spacing * 0.5f : 0.0f);
        const float y = r + 1.0f + row * spacing * 0.8660254f;
        world->x[i] = world->px[i] = fminf(x, world->width - r);
        world->y[i] = world->py[i] = fminf(y, world->height - r);
        world->color[i] = (uint8_t)((uint32_t)i * BAND_COUNT / world->count);
    }
}

static int grid_index(float cell, uint16_t cells)
{
    if (!(cell >= 0.0f)) {   /* also catches NaN */
        return 0;
    }
    return cell >= (float)(cells - 1U) ? cells - 1 : (int)cell;
}

static void build_grid(physics_world_t *world)
{
    const size_t cells = (size_t)world->grid_w * world->grid_h;
    uint16_t *start = world->cell_start;
    memset(start, 0, sizeof(uint16_t) * (cells + 1U));
    const float inv = 1.0f / world->cell_size;
    for (uint16_t i = 0; i < world->count; ++i) {
        /* Clamp in float before converting: an out-of-range or NaN float to int
         * conversion is undefined, and the cell index addresses the grid. */
        const int cx = grid_index(world->x[i] * inv, world->grid_w);
        const int cy = grid_index(world->y[i] * inv, world->grid_h);
        const uint16_t cell = (uint16_t)(cy * world->grid_w + cx);
        world->ball_cell[i] = cell;
        ++start[cell + 1U];
    }
    for (size_t c = 0; c < cells; ++c) {
        start[c + 1U] += start[c];
    }
    /* Fill using a running cursor that is restored afterwards. */
    for (uint16_t i = 0; i < world->count; ++i) {
        world->cell_items[start[world->ball_cell[i]]++] = i;
    }
    for (size_t c = cells; c > 0; --c) {
        start[c] = start[c - 1U];
    }
    start[0] = 0;
}

static void separate(physics_world_t *world, uint16_t a, uint16_t b, float min_dist)
{
    float dx = world->x[b] - world->x[a], dy = world->y[b] - world->y[a];
    float d2 = dx * dx + dy * dy;
    if (d2 >= min_dist * min_dist) {
        return;
    }
    if (d2 < 1e-6f) {
        /* Coincident: split along a deterministic index-dependent axis. */
        dx = (a & 1) ? 0.01f : -0.01f;
        dy = 0.01f;
        d2 = dx * dx + dy * dy;
    }
    const float d = sqrtf(d2);
    const float push = (min_dist - d) * 0.5f / d;
    world->x[a] -= dx * push;
    world->y[a] -= dy * push;
    world->x[b] += dx * push;
    world->y[b] += dy * push;
}

static void solve_cell_pair(physics_world_t *world, int cell, int other, float min_dist)
{
    const uint16_t *items = world->cell_items, *start = world->cell_start;
    for (uint16_t i = start[cell]; i < start[cell + 1]; ++i) {
        for (uint16_t k = start[other]; k < start[other + 1]; ++k) {
            separate(world, items[i], items[k], min_dist);
        }
    }
}

static void solve_ball_contacts(physics_world_t *world)
{
    /* Visit each cell once and only its forward half-neighbourhood, so every
     * pair is tested exactly once without index comparisons or divisions. */
    const float min_dist = 2.0f * world->radius;
    const int gw = world->grid_w, gh = world->grid_h;
    const uint16_t *items = world->cell_items, *start = world->cell_start;
    for (int cy = 0; cy < gh; ++cy) {
        for (int cx = 0; cx < gw; ++cx) {
            const int cell = cy * gw + cx;
            const uint16_t first = start[cell], last = start[cell + 1];
            if (first == last) {
                continue;
            }
            for (uint16_t i = first; i < last; ++i) {
                for (uint16_t k = i + 1; k < last; ++k) {
                    separate(world, items[i], items[k], min_dist);
                }
            }
            if (cx + 1 < gw) {
                solve_cell_pair(world, cell, cell + 1, min_dist);
            }
            if (cy + 1 < gh) {
                if (cx > 0) {
                    solve_cell_pair(world, cell, cell + gw - 1, min_dist);
                }
                solve_cell_pair(world, cell, cell + gw, min_dist);
                if (cx + 1 < gw) {
                    solve_cell_pair(world, cell, cell + gw + 1, min_dist);
                }
            }
        }
    }
}

static void push_out_of_circle(physics_world_t *world, uint16_t i, float cx, float cy, float radius)
{
    const float reach = radius + world->radius;
    const float dx = world->x[i] - cx, dy = world->y[i] - cy;
    const float d2 = dx * dx + dy * dy;
    if (d2 >= reach * reach) {
        return;
    }
    if (d2 < 1e-6f) {
        world->y[i] = cy - reach;
        return;
    }
    const float scale = reach / sqrtf(d2);
    world->x[i] = cx + dx * scale;
    world->y[i] = cy + dy * scale;
}

static void solve_obstacles(physics_world_t *world, const physics_forces_t *forces, float blend)
{
    const float cx = world->width * 0.5f, cy = world->height * 0.5f;
    for (uint16_t i = 0; i < world->count; ++i) {
        const float dx = world->x[i] - cx, dy = world->y[i] - cy;
        const bool near_pegs = dx * dx + dy * dy < world->peg_reach_sq;
        for (uint8_t p = 0; near_pegs && p < world->peg_count; ++p) {
            push_out_of_circle(world, i, world->pegs[p].x, world->pegs[p].y, world->pegs[p].radius);
        }
        for (uint8_t p = 0; p < forces->pusher_count; ++p) {
            const physics_pusher_t *pusher = &forces->pushers[p];
            if (!pusher->active) {
                continue;
            }
            /* Sweep the finger through the tick so fast swipes still sweep balls. */
            const float from_x = pusher->was_active ? pusher->prev_x : pusher->x;
            const float from_y = pusher->was_active ? pusher->prev_y : pusher->y;
            push_out_of_circle(world, i, from_x + (pusher->x - from_x) * blend,
                               from_y + (pusher->y - from_y) * blend, pusher->radius);
        }
    }
}

static void solve_walls(physics_world_t *world)
{
    const float r = world->radius;
    const float max_x = world->width - r, max_y = world->height - r;
    for (uint16_t i = 0; i < world->count; ++i) {
        if (world->x[i] < r) {
            const float vx = world->x[i] - world->px[i];
            world->x[i] = r;
            world->px[i] = r + vx * WALL_BOUNCE;
        } else if (world->x[i] > max_x) {
            const float vx = world->x[i] - world->px[i];
            world->x[i] = max_x;
            world->px[i] = max_x + vx * WALL_BOUNCE;
        }
        if (world->y[i] < r) {
            const float vy = world->y[i] - world->py[i];
            world->y[i] = r;
            world->py[i] = r + vy * WALL_BOUNCE;
        } else if (world->y[i] > max_y) {
            const float vy = world->y[i] - world->py[i];
            world->y[i] = max_y;
            world->py[i] = max_y + vy * WALL_BOUNCE;
        }
    }
}

static void integrate(physics_world_t *world, const physics_forces_t *forces, float h)
{
    const float cx = world->width * 0.5f, cy = world->height * 0.5f;
    const float swirl = forces->swirl_rate * SWIRL_GAIN;
    const float h2 = h * h;
    for (uint16_t i = 0; i < world->count; ++i) {
        float vx = (world->x[i] - world->px[i]) * VELOCITY_RETAIN;
        float vy = (world->y[i] - world->py[i]) * VELOCITY_RETAIN;
        const float speed2 = vx * vx + vy * vy;
        if (speed2 > MAX_STEP_PX * MAX_STEP_PX) {
            const float scale = MAX_STEP_PX / sqrtf(speed2);
            vx *= scale;
            vy *= scale;
        }
        /* Clockwise tangent about the centre (screen y points down). */
        const float ax = forces->gravity_x - swirl * (world->y[i] - cy);
        const float ay = forces->gravity_y + swirl * (world->x[i] - cx);
        world->px[i] = world->x[i];
        world->py[i] = world->y[i];
        world->x[i] += vx + ax * h2;
        world->y[i] += vy + ay * h2;
    }
}

void physics_step(physics_world_t *world, const physics_forces_t *forces, float dt)
{
    const float h = dt / SUBSTEPS;
    for (int step = 1; step <= SUBSTEPS; ++step) {
        integrate(world, forces, h);
        const float blend = (float)step / SUBSTEPS;
        /* Balls move a fraction of a cell between iterations; one grid per
         * substep keeps every contact within the 3x3 neighbourhood. */
        build_grid(world);
        for (int it = 0; it < SOLVER_ITERATIONS; ++it) {
            solve_ball_contacts(world);
            solve_obstacles(world, forces, blend);
            solve_walls(world);
        }
    }
}

static float random_unit(uint32_t *rng)
{
    /* xorshift32: deterministic for Host replay. */
    uint32_t v = *rng;
    v ^= v << 13;
    v ^= v >> 17;
    v ^= v << 5;
    *rng = v;
    return (float)(v >> 8) * (1.0f / 16777216.0f);
}

void physics_scatter(physics_world_t *world, float strength, float gravity_x, float gravity_y,
                     uint32_t *rng, float dt)
{
    /* Fling against gravity; with gravity in-plane near zero, fling outward. */
    const float plane = sqrtf(gravity_x * gravity_x + gravity_y * gravity_y);
    const bool directed = plane > 0.2f;
    const float base = directed ? atan2f(-gravity_y, -gravity_x) : 0.0f;
    const float h = dt / SUBSTEPS;
    for (uint16_t i = 0; i < world->count; ++i) {
        const float spread = (random_unit(rng) * 2.0f - 1.0f) * SCATTER_SPREAD_RAD;
        const float angle = directed ? base + spread : random_unit(rng) * 6.2831853f;
        const float speed = SCATTER_SPEED_PX_S * strength * (0.45f + 0.55f * random_unit(rng));
        world->px[i] = world->x[i] - cosf(angle) * speed * h;
        world->py[i] = world->y[i] - sinf(angle) * speed * h;
    }
}

float physics_mean_speed(const physics_world_t *world, float dt)
{
    if (!world->count) {
        return 0.0f;
    }
    const float h = dt / SUBSTEPS;
    float total = 0.0f;
    for (uint16_t i = 0; i < world->count; ++i) {
        const float vx = world->x[i] - world->px[i], vy = world->y[i] - world->py[i];
        total += sqrtf(vx * vx + vy * vy) / h;
    }
    return total / world->count;
}
