#include "lizard_game.h"

#include "LCD.h"
#include "camera.h"
#include "collision.h"
#include "timer_utils.h"
#include "Game1Sound.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define SCREEN_W 240
#define SCREEN_H 240

#define MAP_W 960
#define MAP_H 960

#define PLAYER_W 18
#define PLAYER_H 12
#define PLAYER_SPEED_CARDINAL 5
#define PLAYER_SPEED_DIAGONAL 4

#define TIME_LIMIT_MS 60000UL
#define FALCON_ROTATE_MS 1800UL
#define PLAYER_ANIM_MS 150UL

#define COIN_SCORE 100
#define TIME_BONUS_PER_SEC 5

#define WALL_COUNT   8
#define STREAM_COUNT 4
#define TRAP_COUNT   5
#define COIN_COUNT   10
#define BUSH_COUNT   7

/* Colour indices based on the default LCD palette. */
#define COLOUR_LAND             6   /* yellow */
#define COLOUR_LAND_GRAIN_DARK 12   /* brown */
#define COLOUR_LAND_GRAIN_LIGHT 10   /* gold */
#define COLOUR_HUD_TEXT         0   /* black */
#define COLOUR_WALL             12   /* brown */
#define COLOUR_WALL_MORTAR      13   /* grey */
#define COLOUR_WALL_SHADE       5    /* orange */
#define COLOUR_STREAM           4    /* blue */
#define COLOUR_STREAM_FOAM      14   /* cyan */
#define COLOUR_STREAM_GLINT     1    /* white */
#define COLOUR_TRAP             2    /* red */
#define COLOUR_TRAP_DARK        0    /* black */
#define COLOUR_TRAP_METAL       13   /* grey */
#define COLOUR_COIN             10   /* gold */
#define COLOUR_COIN_OUTLINE     5    /* orange */
#define COLOUR_HOME             3    /* green */
#define COLOUR_LIZARD           3    /* green */
#define COLOUR_LIZARD_EDGE      9    /* navy */
#define COLOUR_LIZARD_BELLY     10   /* gold / light belly */
#define COLOUR_LIZARD_SPOT      5    /* orange-yellow spots */
#define COLOUR_LIZARD_EYE       1    /* white */
#define COLOUR_BUSH             9    /* dark foliage */
#define COLOUR_BUSH_LIGHT       3    /* foliage highlight */
#define COLOUR_FALCON           0    /* black */
#define COLOUR_FOV              2    /* red */
#define COLOUR_START            14   /* cyan */

typedef enum {
    FALCON_NORTH = 0,
    FALCON_EAST,
    FALCON_SOUTH,
    FALCON_WEST
} FalconState;

typedef enum {
    LIZARD_IDLE = 0,
    LIZARD_MOVING
} LizardAnimState;

typedef enum {
    FACE_UP = 0,
    FACE_RIGHT,
    FACE_DOWN,
    FACE_LEFT
} FacingDir;

typedef struct {
    Rect_t rect;
    bool collected;
} Coin_t;

typedef struct {
    Rect_t body;
    FacingDir facing;
    LizardAnimState anim_state;
    bool anim_toggle;
    uint32_t last_anim_tick;
} Lizard_t;

static Lizard_t g_lizard;
static Rect_t g_walls[WALL_COUNT];
static Rect_t g_streams[STREAM_COUNT];
static Rect_t g_traps[TRAP_COUNT];
static Rect_t g_bushes[BUSH_COUNT];
static Coin_t g_coins[COIN_COUNT];
static Rect_t g_home;
static Rect_t g_start_zone;

static int g_score = 0;
static bool g_game_over = false;
static bool g_win = false;
static LizardDeathReason g_death_reason = LIZARD_DEATH_NONE;
static uint32_t g_start_tick = 0;
static uint32_t g_last_falcon_tick = 0;
static FalconState g_falcon_state = FALCON_NORTH;

static const int16_t FALCON_X = 540;
static const int16_t FALCON_Y = 320;
static const uint16_t FALCON_RADIUS = 250;
static const uint16_t FALCON_HALF_ANGLE = 35;

static int16_t clamp_i16(int32_t value, int16_t min_v, int16_t max_v) {
    if (value < min_v) return min_v;
    if (value > max_v) return max_v;
    return (int16_t)value;
}

static Rect_t MakeRect(int16_t x, int16_t y, uint16_t w, uint16_t h) {
    Rect_t r;
    r.x = x;
    r.y = y;
    r.w = w;
    r.h = h;
    return r;
}

static int32_t clamp_i32(int32_t value, int32_t min_v, int32_t max_v) {
    if (value < min_v) return min_v;
    if (value > max_v) return max_v;
    return value;
}

static void DrawLineScreenClipped(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint8_t colour);

/* Quick screen-space test used by the clipped drawing helpers. */
static bool ScreenRectIntersects(int32_t x, int32_t y, int32_t w, int32_t h) {
    if (w <= 0 || h <= 0) return false;
    if (x + w <= 0) return false;
    if (y + h <= 0) return false;
    if (x >= SCREEN_W) return false;
    if (y >= SCREEN_H) return false;
    return true;
}

static void DrawPixelScreenClipped(int32_t x, int32_t y, uint8_t colour) {
    if (x < 0 || x >= SCREEN_W || y < 0 || y >= SCREEN_H) return;
    LCD_Set_Pixel((uint16_t)x, (uint16_t)y, colour);
}

/*
 * Draw a rectangle after clipping it against the LCD boundaries.
 * This prevents negative screen coordinates from being passed into LCD_Draw_Rect().
 */
static void DrawRectScreenClipped(int32_t x, int32_t y, int32_t w, int32_t h, uint8_t colour, uint8_t filled) {
    if (!ScreenRectIntersects(x, y, w, h)) return;

    if (!filled) {
        DrawLineScreenClipped(x, y, x + w - 1, y, colour);
        DrawLineScreenClipped(x, y + h - 1, x + w - 1, y + h - 1, colour);
        DrawLineScreenClipped(x, y, x, y + h - 1, colour);
        DrawLineScreenClipped(x + w - 1, y, x + w - 1, y + h - 1, colour);
        return;
    }

    int32_t x0 = clamp_i32(x, 0, SCREEN_W - 1);
    int32_t y0 = clamp_i32(y, 0, SCREEN_H - 1);
    int32_t x1 = clamp_i32(x + w - 1, 0, SCREEN_W - 1);
    int32_t y1 = clamp_i32(y + h - 1, 0, SCREEN_H - 1);

    if (x1 < x0 || y1 < y0) return;

    LCD_Draw_Rect((uint16_t)x0, (uint16_t)y0, (uint16_t)(x1 - x0 + 1), (uint16_t)(y1 - y0 + 1), colour, 1);
}

static void DrawHSpanScreenClipped(int32_t x0, int32_t x1, int32_t y, uint8_t colour) {
    if (y < 0 || y >= SCREEN_H) return;
    if (x0 > x1) {
        int32_t t = x0; x0 = x1; x1 = t;
    }
    if (x1 < 0 || x0 >= SCREEN_W) return;
    x0 = clamp_i32(x0, 0, SCREEN_W - 1);
    x1 = clamp_i32(x1, 0, SCREEN_W - 1);
    LCD_Draw_Rect((uint16_t)x0, (uint16_t)y, (uint16_t)(x1 - x0 + 1), 1, colour, 1);
}

/* Draw a circle safely even when the centre or part of the radius is off-screen. */
static void DrawCircleScreenClipped(int32_t x0, int32_t y0, int32_t radius, uint8_t colour, uint8_t filled) {
    if (radius <= 0) return;
    if (x0 + radius < 0 || x0 - radius >= SCREEN_W || y0 + radius < 0 || y0 - radius >= SCREEN_H) {
        return;
    }
    if (x0 - radius >= 0 && x0 + radius < SCREEN_W && y0 - radius >= 0 && y0 + radius < SCREEN_H) {
        LCD_Draw_Circle((uint16_t)x0, (uint16_t)y0, (uint16_t)radius, colour, filled);
        return;
    }

    int32_t x = radius;
    int32_t y = 0;
    int32_t err = 1 - radius;

    while (x >= y) {
        if (filled) {
            DrawHSpanScreenClipped(x0 - x, x0 + x, y0 + y, colour);
            DrawHSpanScreenClipped(x0 - x, x0 + x, y0 - y, colour);
            DrawHSpanScreenClipped(x0 - y, x0 + y, y0 + x, colour);
            DrawHSpanScreenClipped(x0 - y, x0 + y, y0 - x, colour);
        } else {
            DrawPixelScreenClipped(x0 + x, y0 + y, colour);
            DrawPixelScreenClipped(x0 + y, y0 + x, colour);
            DrawPixelScreenClipped(x0 - y, y0 + x, colour);
            DrawPixelScreenClipped(x0 - x, y0 + y, colour);
            DrawPixelScreenClipped(x0 - x, y0 - y, colour);
            DrawPixelScreenClipped(x0 - y, y0 - x, colour);
            DrawPixelScreenClipped(x0 + y, y0 - x, colour);
            DrawPixelScreenClipped(x0 + x, y0 - y, colour);
        }

        ++y;
        if (err < 0) {
            err += 2 * y + 1;
        } else {
            --x;
            err += 2 * (y - x) + 1;
        }
    }
}

static int ComputeOutCode(int32_t x, int32_t y) {
    enum { INSIDE = 0, LEFT = 1, RIGHT = 2, BOTTOM = 4, TOP = 8 };
    int code = INSIDE;
    if (x < 0) code |= LEFT;
    else if (x >= SCREEN_W) code |= RIGHT;
    if (y < 0) code |= TOP;
    else if (y >= SCREEN_H) code |= BOTTOM;
    return code;
}

/*
 * Clip a line segment using a Cohen-Sutherland style algorithm before drawing.
 * This keeps diagonal FOV lines and animated water highlights visible at edges.
 */
static void DrawLineScreenClipped(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint8_t colour) {
    enum { LEFT = 1, RIGHT = 2, BOTTOM = 4, TOP = 8 };

    int code0 = ComputeOutCode(x0, y0);
    int code1 = ComputeOutCode(x1, y1);

    while (1) {
        if (!(code0 | code1)) {
            LCD_Draw_Line((uint16_t)x0, (uint16_t)y0, (uint16_t)x1, (uint16_t)y1, colour);
            return;
        }
        if (code0 & code1) {
            return;
        }

        int code_out = code0 ? code0 : code1;
        int32_t x = 0, y = 0;

        if (code_out & TOP) {
            y = 0;
            x = x0 + (x1 - x0) * (0 - y0) / (y1 - y0);
        } else if (code_out & BOTTOM) {
            y = SCREEN_H - 1;
            x = x0 + (x1 - x0) * ((SCREEN_H - 1) - y0) / (y1 - y0);
        } else if (code_out & RIGHT) {
            x = SCREEN_W - 1;
            y = y0 + (y1 - y0) * ((SCREEN_W - 1) - x0) / (x1 - x0);
        } else {
            x = 0;
            y = y0 + (y1 - y0) * (0 - x0) / (x1 - x0);
        }

        if (code_out == code0) {
            x0 = x; y0 = y; code0 = ComputeOutCode(x0, y0);
        } else {
            x1 = x; y1 = y; code1 = ComputeOutCode(x1, y1);
        }
    }
}

/* Convert a world-space rectangle to screen space and draw it with clipping. */
static void DrawRectWorldClipped(int16_t world_x, int16_t world_y, uint16_t w, uint16_t h, uint8_t colour, uint8_t filled) {
    int16_t sx, sy;
    Camera_WorldToScreen(world_x, world_y, &sx, &sy);
    DrawRectScreenClipped(sx, sy, w, h, colour, filled);
}

static void DrawCircleWorldClipped(int16_t world_x, int16_t world_y, uint16_t radius, uint8_t colour, uint8_t filled) {
    int16_t sx, sy;
    Camera_WorldToScreen(world_x, world_y, &sx, &sy);
    DrawCircleScreenClipped(sx, sy, radius, colour, filled);
}

static void DrawLineWorldClipped(int16_t wx0, int16_t wy0, int16_t wx1, int16_t wy1, uint8_t colour) {
    int16_t sx0, sy0, sx1, sy1;
    Camera_WorldToScreen(wx0, wy0, &sx0, &sy0);
    Camera_WorldToScreen(wx1, wy1, &sx1, &sy1);
    DrawLineScreenClipped(sx0, sy0, sx1, sy1, colour);
}

/*
 * Build the static world geometry: walls, streams, traps, bushes, coins,
 * the start region, and the home target.
 */
static void BuildWorld(void) {
    g_start_zone = MakeRect(50, 820, 90, 80);
    g_home       = MakeRect(820, 70, 80, 60);

    g_walls[0] = MakeRect(300, 720, 260, 60);
    g_walls[1] = MakeRect(620, 620, 70, 220);
    g_walls[2] = MakeRect(300, 360, 60, 260);
    g_walls[3] = MakeRect(440, 220, 260, 70);
    g_walls[4] = MakeRect(760, 240, 60, 260);
    g_walls[5] = MakeRect(160, 140, 180, 60);
    g_walls[6] = MakeRect(140, 520, 120, 60);
    g_walls[7] = MakeRect(460, 820, 260, 50);

    /* Streams and bridge openings create multiple route choices. */
    g_streams[0] = MakeRect(140, 470, 150, 40);
    g_streams[1] = MakeRect(380, 470, 170, 40);
    g_streams[2] = MakeRect(640, 470, 170, 40);
    g_streams[3] = MakeRect(520, 560, 40, 160);

    g_traps[0] = MakeRect(180, 260, 90, 80);
    g_traps[1] = MakeRect(720, 270, 80, 90);
    g_traps[2] = MakeRect(700, 650, 110, 80);
    g_traps[3] = MakeRect(430, 850, 90, 55);
    g_traps[4] = MakeRect(820, 560, 70, 70);
    g_bushes[0] = MakeRect(420, 150, 44, 34);
    g_bushes[1] = MakeRect(520, 120, 46, 34);
    g_bushes[2] = MakeRect(620, 165, 44, 34);
    g_bushes[3] = MakeRect(410, 290, 48, 36);
    g_bushes[4] = MakeRect(540, 270, 50, 38);
    g_bushes[5] = MakeRect(640, 300, 44, 34);
    g_bushes[6] = MakeRect(500, 390, 48, 36);

    g_coins[0].rect = MakeRect(170, 760, 16, 16);
    g_coins[1].rect = MakeRect(250, 640, 16, 16);
    g_coins[2].rect = MakeRect(410, 640, 16, 16);
    g_coins[3].rect = MakeRect(740, 820, 16, 16);
    g_coins[4].rect = MakeRect(760, 540, 16, 16);
    g_coins[5].rect = MakeRect(600, 420, 16, 16);
    g_coins[6].rect = MakeRect(260, 430, 16, 16);
    g_coins[7].rect = MakeRect(370, 150, 16, 16);
    g_coins[8].rect = MakeRect(670, 150, 16, 16);
    g_coins[9].rect = MakeRect(860, 180, 16, 16);

    for (int i = 0; i < COIN_COUNT; ++i) {
        g_coins[i].collected = false;
    }
}

static int16_t PlayerCenterX(void) {
    return g_lizard.body.x + (int16_t)g_lizard.body.w / 2;
}

static int16_t PlayerCenterY(void) {
    return g_lizard.body.y + (int16_t)g_lizard.body.h / 2;
}

/* Return true when the lizard centre is inside any hiding bush. */
static bool IsHiddenInBush(void) {
    int16_t cx = PlayerCenterX();
    int16_t cy = PlayerCenterY();

    for (int i = 0; i < BUSH_COUNT; ++i) {
        if (Point_In_Rect(cx, cy, &g_bushes[i])) {
            return true;
        }
    }
    return false;
}

static bool CollidesWithSolid(const Rect_t *test) {
    if (test->x < 0 || test->y < 0) return true;
    if ((int32_t)test->x + test->w > MAP_W) return true;
    if ((int32_t)test->y + test->h > MAP_H) return true;

    for (int i = 0; i < WALL_COUNT; ++i) {
        if (Rect_Collide(test, &g_walls[i])) {
            return true;
        }
    }
    return false;
}

static bool CollidesWithStream(const Rect_t *test) {
    for (int i = 0; i < STREAM_COUNT; ++i) {
        if (Rect_Collide(test, &g_streams[i])) {
            return true;
        }
    }
    return false;
}

static bool CollidesWithTrap(const Rect_t *test) {
    for (int i = 0; i < TRAP_COUNT; ++i) {
        if (Rect_Collide(test, &g_traps[i])) {
            return true;
        }
    }
    return false;
}

static void UpdateFacing(int8_t move_x, int8_t move_y) {
    if (move_x > 0) g_lizard.facing = FACE_RIGHT;
    else if (move_x < 0) g_lizard.facing = FACE_LEFT;
    else if (move_y < 0) g_lizard.facing = FACE_UP;
    else if (move_y > 0) g_lizard.facing = FACE_DOWN;
}

static void UpdateAnimation(bool moving) {
    uint32_t now = Timer_GetTick();
    g_lizard.anim_state = moving ? LIZARD_MOVING : LIZARD_IDLE;

    if (moving && Timer_IsTimeout(g_lizard.last_anim_tick, PLAYER_ANIM_MS)) {
        g_lizard.anim_toggle = !g_lizard.anim_toggle;
        g_lizard.last_anim_tick = now;
    }

    if (!moving) {
        g_lizard.anim_toggle = false;
    }
}

/*
 * Move the lizard in world coordinates.
 * Movement is rejected if the proposed rectangle collides with solid walls.
 */
static void TryMovePlayer(int8_t move_x, int8_t move_y, bool moving) {
    int16_t speed = (move_x != 0 && move_y != 0) ? PLAYER_SPEED_DIAGONAL : PLAYER_SPEED_CARDINAL;
    int16_t dx = move_x * speed;
    int16_t dy = move_y * speed;

    if (!moving) {
        dx = 0;
        dy = 0;
    }

    if (dx != 0) {
        Rect_t test = g_lizard.body;
        test.x = clamp_i16((int32_t)test.x + dx, -32768, 32767);
        if (!CollidesWithSolid(&test)) {
            g_lizard.body.x = test.x;
        }
    }

    if (dy != 0) {
        Rect_t test = g_lizard.body;
        test.y = clamp_i16((int32_t)test.y + dy, -32768, 32767);
        if (!CollidesWithSolid(&test)) {
            g_lizard.body.y = test.y;
        }
    }
}

static int16_t FalconAngleDeg(void) {
    switch (g_falcon_state) {
        case FALCON_NORTH: return 0;
        case FALCON_EAST:  return 90;
        case FALCON_SOUTH: return 180;
        case FALCON_WEST:  return 270;
        default: return 0;
    }
}

/* Rotate the falcon's scout sector at a fixed time interval. */
static void UpdateFalcon(void) {
    if (Timer_IsTimeout(g_last_falcon_tick, FALCON_ROTATE_MS)) {
        g_last_falcon_tick = Timer_GetTick();
        g_falcon_state = (FalconState)((g_falcon_state + 1) % 4);
    }
}

/* Remove coins and increase score when the lizard reaches them. */
static void CheckCoinCollection(void) {
    for (int i = 0; i < COIN_COUNT; ++i) {
        if (!g_coins[i].collected && Rect_Collide(&g_lizard.body, &g_coins[i].rect)) {
            g_coins[i].collected = true;
            g_score += COIN_SCORE;
            Game1Sound_PlayCoin();
        }
    }
}

/* Evaluate terminal conditions: timeout, stream, trap, falcon detection, or home. */
static void CheckFailureAndWin(void) {
    uint32_t elapsed = Timer_GetTick() - g_start_tick;
    uint32_t remain_ms = (elapsed >= TIME_LIMIT_MS) ? 0 : (TIME_LIMIT_MS - elapsed);

    if (remain_ms == 0) {
        g_game_over = true;
        g_death_reason = LIZARD_DEATH_TIMEOUT;
        return;
    }

    if (CollidesWithStream(&g_lizard.body)) {
        g_game_over = true;
        g_death_reason = LIZARD_DEATH_STREAM;
        return;
    }

    if (CollidesWithTrap(&g_lizard.body)) {
        g_game_over = true;
        g_death_reason = LIZARD_DEATH_TRAP;
        return;
    }

    if (!IsHiddenInBush() && Point_In_Sector(PlayerCenterX(), PlayerCenterY(),
                                             FALCON_X, FALCON_Y,
                                             FALCON_RADIUS,
                                             FalconAngleDeg(), FALCON_HALF_ANGLE)) {
        g_game_over = true;
        g_death_reason = LIZARD_DEATH_FALCON;
        return;
    }

    if (Rect_Collide(&g_lizard.body, &g_home)) {
        g_win = true;
        g_score += (int)(remain_ms / 1000U) * TIME_BONUS_PER_SEC;
    }
}

/*
 * Deterministic 2D hash used for ground texture.
 * The same world coordinate always produces the same pattern, so the grain is
 * fixed to the map instead of flickering like random noise.
 */
static uint32_t Hash2D(int32_t x, int32_t y) {
    uint32_t h = (uint32_t)(x * 374761393u + y * 668265263u);
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

/*
 * Draw the yellow ground and add stable grain-like pixels.
 * The texture is sampled from world coordinates so it scrolls naturally with
 * the camera.
 */
static void DrawLandBackground(void) {
    LCD_Fill_Buffer(COLOUR_LAND);

    for (int32_t sy = 0; sy < SCREEN_H; sy += 4) {
        for (int32_t sx = 0; sx < SCREEN_W; sx += 4) {
            int32_t wx = g_camera.x + sx;
            int32_t wy = g_camera.y + sy;
            uint32_t h = Hash2D(wx >> 1, wy >> 1);

            if ((h & 0x0Fu) == 0u) {
                DrawPixelScreenClipped(sx, sy, COLOUR_LAND_GRAIN_DARK);
                if ((h & 0x40u) != 0u) {
                    DrawPixelScreenClipped(sx + 1, sy, COLOUR_LAND_GRAIN_DARK);
                }
            } else if ((h & 0x1Fu) == 1u) {
                DrawPixelScreenClipped(sx, sy, COLOUR_LAND_GRAIN_LIGHT);
            } else if ((h & 0x7Fu) == 2u) {
                DrawRectScreenClipped(sx, sy, 2, 2, COLOUR_LAND_GRAIN_DARK, 1);
            }
        }
    }
}

/* Render a wall rectangle as staggered brickwork instead of a flat block. */
static void DrawBrickWallRect(const Rect_t *rect) {
    if (!Camera_IsRectVisible(rect->x, rect->y, rect->w, rect->h)) {
        return;
    }

    int16_t sx, sy;
    Camera_WorldToScreen(rect->x, rect->y, &sx, &sy);
    DrawRectScreenClipped(sx, sy, rect->w, rect->h, COLOUR_WALL, 1);

    const int brick_h = 10;
    const int brick_w = 20;
    for (int row = 0; row <= (int)rect->h / brick_h; ++row) {
        int32_t y = sy + row * brick_h;
        DrawRectScreenClipped(sx, y, rect->w, 1, COLOUR_WALL_MORTAR, 1);

        int offset = (row & 1) ? (brick_w / 2) : 0;
        for (int x = sx + offset; x < sx + (int32_t)rect->w; x += brick_w) {
            DrawRectScreenClipped(x, y, 1, brick_h + 1, COLOUR_WALL_MORTAR, 1);
            if (((x / brick_w) + row) & 1) {
                DrawRectScreenClipped(x + 1, y + 1, brick_w - 3, brick_h - 2, COLOUR_WALL_SHADE, 0);
            }
        }
    }
    DrawRectScreenClipped(sx, sy, rect->w, rect->h, COLOUR_TRAP_DARK, 0);
}

/* Render stream water with animated highlight lines driven by the system tick. */
static void DrawStreamRect(const Rect_t *rect) {
    if (!Camera_IsRectVisible(rect->x, rect->y, rect->w, rect->h)) {
        return;
    }

    int16_t sx, sy;
    Camera_WorldToScreen(rect->x, rect->y, &sx, &sy);
    DrawRectScreenClipped(sx, sy, rect->w, rect->h, COLOUR_STREAM, 1);

    uint32_t phase = (Timer_GetTick() / 120U) & 0xFFu;
    for (int row = 5; row < (int)rect->h; row += 8) {
        for (int col = 0; col < (int)rect->w; col += 8) {
            int32_t wave = ((col + row + (int)phase) / 6) & 1;
            int32_t y = sy + row + wave;
            DrawLineScreenClipped(sx + col, y, sx + col + 4, y, COLOUR_STREAM_FOAM);
            if ((((col * 3 + row * 5 + (int)phase) >> 2) & 7) == 0) {
                DrawPixelScreenClipped(sx + col + 2, y - 1, COLOUR_STREAM_GLINT);
            }
        }
    }

    for (int x = sx + 2; x < sx + (int32_t)rect->w; x += 16) {
        DrawPixelScreenClipped(x + (int32_t)(phase % 7u), sy + 2 + ((x / 16) & 3), COLOUR_STREAM_GLINT);
    }
    DrawRectScreenClipped(sx, sy, rect->w, rect->h, COLOUR_STREAM_FOAM, 0);
}

/* Draw a trap as a detailed hazard graphic rather than a plain red square. */
static void DrawTrapRect(const Rect_t *rect) {
    if (!Camera_IsRectVisible(rect->x, rect->y, rect->w, rect->h)) {
        return;
    }

    int16_t sx, sy;
    Camera_WorldToScreen(rect->x, rect->y, &sx, &sy);
    DrawRectScreenClipped(sx, sy, rect->w, rect->h, COLOUR_TRAP_DARK, 1);
    DrawRectScreenClipped(sx + 2, sy + 2, rect->w - 4, rect->h - 4, COLOUR_TRAP, 0);

    for (int x = sx + 4; x < sx + (int32_t)rect->w - 4; x += 10) {
        DrawLineScreenClipped(x, sy + 7, x + 4, sy + 2, COLOUR_TRAP_METAL);
        DrawLineScreenClipped(x + 4, sy + 2, x + 8, sy + 7, COLOUR_TRAP_METAL);
        DrawLineScreenClipped(x + 8, sy + 7, x + 12, sy + 2, COLOUR_TRAP_METAL);
    }

    for (int y = sy + 12; y < sy + (int32_t)rect->h - 4; y += 9) {
        DrawLineScreenClipped(sx + 6, y, sx + (int32_t)rect->w - 7, y, COLOUR_TRAP);
    }

    int32_t cx = sx + (int32_t)rect->w / 2;
    int32_t cy = sy + (int32_t)rect->h / 2;
    DrawCircleScreenClipped(cx, cy, 4, COLOUR_TRAP_METAL, 0);
    DrawPixelScreenClipped(cx - 1, cy - 1, COLOUR_TRAP_METAL);
    DrawPixelScreenClipped(cx + 1, cy - 1, COLOUR_TRAP_METAL);
    DrawLineScreenClipped(cx - 2, cy + 2, cx + 2, cy + 2, COLOUR_TRAP_METAL);
}

static void DrawStyledWorldGeometry(void) {
    for (int i = 0; i < WALL_COUNT; ++i) {
        DrawBrickWallRect(&g_walls[i]);
    }
    for (int i = 0; i < STREAM_COUNT; ++i) {
        DrawStreamRect(&g_streams[i]);
    }
    for (int i = 0; i < TRAP_COUNT; ++i) {
        DrawTrapRect(&g_traps[i]);
    }
}

static void DrawWorldBorder(void) {
    DrawLineWorldClipped(0, 0, MAP_W - 1, 0, COLOUR_WALL);
    DrawLineWorldClipped(0, MAP_H - 1, MAP_W - 1, MAP_H - 1, COLOUR_WALL);
    DrawLineWorldClipped(0, 0, 0, MAP_H - 1, COLOUR_WALL);
    DrawLineWorldClipped(MAP_W - 1, 0, MAP_W - 1, MAP_H - 1, COLOUR_WALL);
}

static void DrawVisibleRects(const Rect_t *rects, int count, uint8_t colour, uint8_t filled) {
    for (int i = 0; i < count; ++i) {
        if (!Camera_IsRectVisible(rects[i].x, rects[i].y, rects[i].w, rects[i].h)) {
            continue;
        }
        DrawRectWorldClipped(rects[i].x, rects[i].y, rects[i].w, rects[i].h, colour, filled);
    }
}

static void DrawCoins(void) {
    for (int i = 0; i < COIN_COUNT; ++i) {
        if (g_coins[i].collected) continue;
        if (!Camera_IsRectVisible(g_coins[i].rect.x, g_coins[i].rect.y, g_coins[i].rect.w, g_coins[i].rect.h)) {
            continue;
        }
        int16_t sx, sy;
        Camera_WorldToScreen(g_coins[i].rect.x, g_coins[i].rect.y, &sx, &sy);
        DrawCircleScreenClipped(sx + 8, sy + 8, 7, COLOUR_COIN, 1);
        DrawCircleScreenClipped(sx + 8, sy + 8, 7, COLOUR_COIN_OUTLINE, 0);
        DrawCircleScreenClipped(sx + 8, sy + 8, 3, 1, 0);
    }
}

static void DrawBushes(bool over_player_only) {
    bool hidden = IsHiddenInBush();

    for (int i = 0; i < BUSH_COUNT; ++i) {
        bool player_in_this_bush = Point_In_Rect(PlayerCenterX(), PlayerCenterY(), &g_bushes[i]);
        if (over_player_only && !player_in_this_bush) {
            continue;
        }
        if (!over_player_only && player_in_this_bush && hidden) {
            /* When the lizard is hiding inside this bush, draw it later above the lizard. */
            continue;
        }

        if (!Camera_IsRectVisible(g_bushes[i].x, g_bushes[i].y, g_bushes[i].w, g_bushes[i].h)) {
            continue;
        }

        int16_t sx, sy;
        Camera_WorldToScreen(g_bushes[i].x, g_bushes[i].y, &sx, &sy);

        DrawCircleScreenClipped(sx + 10, sy + 20, 12, COLOUR_BUSH, 1);
        DrawCircleScreenClipped(sx + 22, sy + 12, 12, COLOUR_BUSH_LIGHT, 1);
        DrawCircleScreenClipped(sx + 32, sy + 22, 12, COLOUR_BUSH, 1);
        DrawCircleScreenClipped(sx + 18, sy + 24, 10, COLOUR_BUSH_LIGHT, 1);
        DrawRectScreenClipped(sx + 12, sy + 26, 12, 8, COLOUR_BUSH, 1);
        DrawCircleScreenClipped(sx + 10, sy + 20, 12, COLOUR_HUD_TEXT, 0);
        DrawCircleScreenClipped(sx + 22, sy + 12, 12, COLOUR_HUD_TEXT, 0);
        DrawCircleScreenClipped(sx + 32, sy + 22, 12, COLOUR_HUD_TEXT, 0);
    }
}

static void DrawHome(void) {
    if (!Camera_IsRectVisible(g_home.x, g_home.y, g_home.w, g_home.h)) {
        return;
    }

    int16_t sx, sy;
    Camera_WorldToScreen(g_home.x, g_home.y, &sx, &sy);
    DrawRectScreenClipped(sx, sy + 18, g_home.w, g_home.h - 18, COLOUR_HOME, 1);
    DrawRectScreenClipped(sx + 10, sy + 8, g_home.w - 20, 18, COLOUR_WALL, 1);
    DrawRectScreenClipped(sx + 28, sy + 32, 18, 28, COLOUR_HUD_TEXT, 1);
}

/* Draw the current falcon scout sector and its dashed detection circle. */
static void DrawFalconFOV(void) {
    int16_t cx, cy;
    int16_t centre_angle = FalconAngleDeg();

    Camera_WorldToScreen(FALCON_X, FALCON_Y, &cx, &cy);

    for (int16_t a = centre_angle - (int16_t)FALCON_HALF_ANGLE;
         a <= centre_angle + (int16_t)FALCON_HALF_ANGLE;
         a += 3) {
        float rad = (float)a * 0.01745329252f;
        int16_t ex = (int16_t)(cx + sinf(rad) * (float)FALCON_RADIUS);
        int16_t ey = (int16_t)(cy - cosf(rad) * (float)FALCON_RADIUS);
        DrawLineScreenClipped(cx, cy, ex, ey, COLOUR_FOV);
    }

    /* Red dashed circle showing the falcon detection radius. */
    for (int16_t a = 0; a < 360; a += 12) {
        if (((a / 12) & 1) != 0) {
            continue;
        }
        float rad1 = (float)a * 0.01745329252f;
        float rad2 = (float)(a + 6) * 0.01745329252f;
        int16_t x1 = (int16_t)(cx + sinf(rad1) * (float)FALCON_RADIUS);
        int16_t y1 = (int16_t)(cy - cosf(rad1) * (float)FALCON_RADIUS);
        int16_t x2 = (int16_t)(cx + sinf(rad2) * (float)FALCON_RADIUS);
        int16_t y2 = (int16_t)(cy - cosf(rad2) * (float)FALCON_RADIUS);
        DrawLineScreenClipped(x1, y1, x2, y2, COLOUR_FOV);
    }
}

static void DrawFalcon(void) {
    int16_t cx, cy;
    Camera_WorldToScreen(FALCON_X, FALCON_Y, &cx, &cy);

    if (cx < -30 || cx > SCREEN_W + 30 || cy < -30 || cy > SCREEN_H + 30) {
        return;
    }

    /* Body. */
    DrawCircleScreenClipped(cx, cy, 9, COLOUR_FALCON, 1);
    DrawCircleScreenClipped(cx, cy, 9, 1, 0);

    /* Wings. */
    DrawLineScreenClipped(cx - 14, cy - 6, cx, cy + 2, COLOUR_FALCON);
    DrawLineScreenClipped(cx + 14, cy - 6, cx, cy + 2, COLOUR_FALCON);
    DrawLineScreenClipped(cx - 12, cy + 6, cx, cy + 2, COLOUR_FALCON);
    DrawLineScreenClipped(cx + 12, cy + 6, cx, cy + 2, COLOUR_FALCON);

    /* Direction arrow / beak. */
    switch (g_falcon_state) {
        case FALCON_NORTH:
            DrawLineScreenClipped(cx, cy - 10, cx, cy - 18, COLOUR_FALCON);
            DrawLineScreenClipped(cx, cy - 18, cx - 3, cy - 14, COLOUR_FALCON);
            DrawLineScreenClipped(cx, cy - 18, cx + 3, cy - 14, COLOUR_FALCON);
            break;
        case FALCON_EAST:
            DrawLineScreenClipped(cx + 10, cy, cx + 18, cy, COLOUR_FALCON);
            DrawLineScreenClipped(cx + 18, cy, cx + 14, cy - 3, COLOUR_FALCON);
            DrawLineScreenClipped(cx + 18, cy, cx + 14, cy + 3, COLOUR_FALCON);
            break;
        case FALCON_SOUTH:
            DrawLineScreenClipped(cx, cy + 10, cx, cy + 18, COLOUR_FALCON);
            DrawLineScreenClipped(cx, cy + 18, cx - 3, cy + 14, COLOUR_FALCON);
            DrawLineScreenClipped(cx, cy + 18, cx + 3, cy + 14, COLOUR_FALCON);
            break;
        case FALCON_WEST:
            DrawLineScreenClipped(cx - 10, cy, cx - 18, cy, COLOUR_FALCON);
            DrawLineScreenClipped(cx - 18, cy, cx - 14, cy - 3, COLOUR_FALCON);
            DrawLineScreenClipped(cx - 18, cy, cx - 14, cy + 3, COLOUR_FALCON);
            break;
        default:
            break;
    }
}

static void DrawChameleonPixel(int32_t sx, int32_t sy, int32_t lx, int32_t ly,
                                FacingDir facing, uint8_t colour) {
    int32_t px = sx;
    int32_t py = sy;

    switch (facing) {
        case FACE_RIGHT:
            px += lx;
            py += ly;
            break;
        case FACE_LEFT:
            px += (PLAYER_W - 1 - lx);
            py += ly;
            break;
        case FACE_UP:
            /* Keep the same 18x12 footprint, but visually move the head to the top. */
            px += lx;
            py += ly;
            break;
        case FACE_DOWN:
        default:
            px += lx;
            py += (PLAYER_H - 1 - ly);
            break;
    }

    DrawPixelScreenClipped(px, py, colour);
}

static void DrawChameleonBlock(int32_t sx, int32_t sy, int32_t lx, int32_t ly,
                               int32_t w, int32_t h, FacingDir facing, uint8_t colour) {
    for (int32_t yy = 0; yy < h; ++yy) {
        for (int32_t xx = 0; xx < w; ++xx) {
            DrawChameleonPixel(sx, sy, lx + xx, ly + yy, facing, colour);
        }
    }
}

static void DrawChameleonCompact(int32_t sx, int32_t sy, FacingDir facing, bool moving, bool step_phase) {
    /*
     * Compact 18x12 chameleon model.
     * The drawing is intentionally kept inside the original PLAYER_W x PLAYER_H box,
     * so the collision body and the apparent character size stay unchanged.
     */

    /* curled tail */
    DrawChameleonBlock(sx, sy, 0, 5, 1, 3, facing, COLOUR_LIZARD_EDGE);
    DrawChameleonBlock(sx, sy, 1, 4, 3, 1, facing, COLOUR_LIZARD_EDGE);
    DrawChameleonBlock(sx, sy, 1, 8, 3, 1, facing, COLOUR_LIZARD_EDGE);
    DrawChameleonBlock(sx, sy, 3, 5, 1, 3, facing, COLOUR_LIZARD_EDGE);
    DrawChameleonBlock(sx, sy, 1, 5, 2, 3, facing, COLOUR_LIZARD);
    DrawChameleonPixel(sx, sy, 2, 6, facing, COLOUR_LAND);
    DrawChameleonPixel(sx, sy, 3, 6, facing, COLOUR_LIZARD_EDGE);

    /* body silhouette */
    DrawChameleonBlock(sx, sy, 4, 3, 8, 7, facing, COLOUR_LIZARD_EDGE);
    DrawChameleonBlock(sx, sy, 5, 2, 6, 9, facing, COLOUR_LIZARD_EDGE);
    DrawChameleonBlock(sx, sy, 5, 3, 7, 6, facing, COLOUR_LIZARD);
    DrawChameleonBlock(sx, sy, 6, 2, 4, 8, facing, COLOUR_LIZARD);

    /* head */
    DrawChameleonBlock(sx, sy, 11, 3, 5, 6, facing, COLOUR_LIZARD_EDGE);
    DrawChameleonBlock(sx, sy, 12, 2, 3, 8, facing, COLOUR_LIZARD_EDGE);
    DrawChameleonBlock(sx, sy, 12, 3, 4, 5, facing, COLOUR_LIZARD);
    DrawChameleonBlock(sx, sy, 13, 2, 2, 7, facing, COLOUR_LIZARD);
    DrawChameleonPixel(sx, sy, 16, 5, facing, COLOUR_LIZARD_EDGE);  /* nose */

    /* belly */
    DrawChameleonBlock(sx, sy, 8, 8, 5, 2, facing, COLOUR_LIZARD_BELLY);
    DrawChameleonBlock(sx, sy, 12, 7, 3, 2, facing, COLOUR_LIZARD_BELLY);

    /* eye */
    DrawChameleonBlock(sx, sy, 13, 3, 3, 3, facing, COLOUR_LIZARD_EYE);
    DrawChameleonPixel(sx, sy, 14, 4, facing, COLOUR_HUD_TEXT);
    DrawChameleonPixel(sx, sy, 15, 3, facing, COLOUR_HUD_TEXT);

    /* crest and chameleon pattern */
    DrawChameleonPixel(sx, sy, 6, 1, facing, COLOUR_LIZARD_SPOT);
    DrawChameleonPixel(sx, sy, 8, 1, facing, COLOUR_LIZARD_SPOT);
    DrawChameleonPixel(sx, sy, 10, 2, facing, COLOUR_LIZARD_SPOT);
    DrawChameleonPixel(sx, sy, 6, 4, facing, COLOUR_LIZARD_SPOT);
    DrawChameleonPixel(sx, sy, 9, 5, facing, COLOUR_LIZARD_SPOT);
    DrawChameleonPixel(sx, sy, 7, 7, facing, COLOUR_LIZARD_SPOT);
    DrawChameleonPixel(sx, sy, 10, 7, facing, COLOUR_LIZARD_SPOT);

    /* legs: two small animation phases, still inside the original footprint */
    int8_t a = (moving && step_phase) ? 1 : 0;
    int8_t b = (moving && !step_phase) ? 1 : 0;

    DrawChameleonPixel(sx, sy, 5, 10, facing, COLOUR_LIZARD_EDGE);
    DrawChameleonPixel(sx, sy, 5 - a, 11, facing, COLOUR_LIZARD_EDGE);
    DrawChameleonPixel(sx, sy, 8, 10, facing, COLOUR_LIZARD_EDGE);
    DrawChameleonPixel(sx, sy, 8 + b, 11, facing, COLOUR_LIZARD_EDGE);
    DrawChameleonPixel(sx, sy, 12, 9, facing, COLOUR_LIZARD_EDGE);
    DrawChameleonPixel(sx, sy, 12 + a, 10, facing, COLOUR_LIZARD_EDGE);
    DrawChameleonPixel(sx, sy, 15, 8, facing, COLOUR_LIZARD_EDGE);
    DrawChameleonPixel(sx, sy, 15 + b, 9, facing, COLOUR_LIZARD_EDGE);

    /* a small mouth line */
    DrawChameleonPixel(sx, sy, 14, 7, facing, COLOUR_LIZARD_EDGE);
    DrawChameleonPixel(sx, sy, 15, 7, facing, COLOUR_LIZARD_EDGE);
}

/* Draw the lizard at its camera-relative screen position. */
/* Draw the original lizard model without changing its gameplay size. */
static void DrawLizard(void) {
    int16_t sx, sy;
    Camera_WorldToScreen(g_lizard.body.x, g_lizard.body.y, &sx, &sy);

    if (sx < -30 || sy < -30 || sx > SCREEN_W + 30 || sy > SCREEN_H + 30) {
        return;
    }

    /* Body. */
    DrawRectScreenClipped(sx, sy, g_lizard.body.w, g_lizard.body.h, COLOUR_LIZARD, 1);
    DrawRectScreenClipped(sx, sy, g_lizard.body.w, g_lizard.body.h, COLOUR_LIZARD_EDGE, 0);

    /* Head and tail / orientation details. */
    switch (g_lizard.facing) {
        case FACE_UP:
            DrawCircleScreenClipped(sx + g_lizard.body.w / 2, sy - 3, 5, COLOUR_LIZARD, 1);
            if (g_lizard.anim_state == LIZARD_MOVING && g_lizard.anim_toggle) {
                DrawLineScreenClipped(sx + 2, sy + 2, sx - 4, sy - 3, COLOUR_HUD_TEXT);
                DrawLineScreenClipped(sx + g_lizard.body.w - 2, sy + 2, sx + g_lizard.body.w + 4, sy - 3, COLOUR_HUD_TEXT);
            }
            DrawLineScreenClipped(sx + g_lizard.body.w / 2, sy + g_lizard.body.h,
                          sx + g_lizard.body.w / 2, sy + g_lizard.body.h + 8, COLOUR_HUD_TEXT);
            break;
        case FACE_RIGHT:
            DrawCircleScreenClipped(sx + g_lizard.body.w + 3, sy + g_lizard.body.h / 2, 5, COLOUR_LIZARD, 1);
            if (g_lizard.anim_state == LIZARD_MOVING && g_lizard.anim_toggle) {
                DrawLineScreenClipped(sx + 4, sy + 2, sx + 1, sy - 4, COLOUR_HUD_TEXT);
                DrawLineScreenClipped(sx + 4, sy + g_lizard.body.h - 2, sx + 1, sy + g_lizard.body.h + 4, COLOUR_HUD_TEXT);
            }
            DrawLineScreenClipped(sx, sy + g_lizard.body.h / 2,
                          sx - 10, sy + g_lizard.body.h / 2, COLOUR_HUD_TEXT);
            break;
        case FACE_DOWN:
            DrawCircleScreenClipped(sx + g_lizard.body.w / 2, sy + g_lizard.body.h + 3, 5, COLOUR_LIZARD, 1);
            if (g_lizard.anim_state == LIZARD_MOVING && g_lizard.anim_toggle) {
                DrawLineScreenClipped(sx + 2, sy + g_lizard.body.h - 2, sx - 4, sy + g_lizard.body.h + 3, COLOUR_HUD_TEXT);
                DrawLineScreenClipped(sx + g_lizard.body.w - 2, sy + g_lizard.body.h - 2,
                              sx + g_lizard.body.w + 4, sy + g_lizard.body.h + 3, COLOUR_HUD_TEXT);
            }
            DrawLineScreenClipped(sx + g_lizard.body.w / 2, sy,
                          sx + g_lizard.body.w / 2, sy - 8, COLOUR_HUD_TEXT);
            break;
        case FACE_LEFT:
        default:
            DrawCircleScreenClipped(sx - 3, sy + g_lizard.body.h / 2, 5, COLOUR_LIZARD, 1);
            if (g_lizard.anim_state == LIZARD_MOVING && g_lizard.anim_toggle) {
                DrawLineScreenClipped(sx + g_lizard.body.w - 4, sy + 2, sx + g_lizard.body.w + 2, sy - 4, COLOUR_HUD_TEXT);
                DrawLineScreenClipped(sx + g_lizard.body.w - 4, sy + g_lizard.body.h - 2,
                              sx + g_lizard.body.w + 2, sy + g_lizard.body.h + 4, COLOUR_HUD_TEXT);
            }
            DrawLineScreenClipped(sx + g_lizard.body.w, sy + g_lizard.body.h / 2,
                          sx + g_lizard.body.w + 10, sy + g_lizard.body.h / 2, COLOUR_HUD_TEXT);
            break;
    }

    if (IsHiddenInBush() && sx >= 2 && sy >= 12 && sx < SCREEN_W - 24) {
        LCD_printString("HIDE", (uint16_t)(sx - 2), (uint16_t)(sy - 12), COLOUR_HUD_TEXT, 1);
    }
}

static void DrawHUD(void) {
    char buf[32];
    uint32_t elapsed = Timer_GetTick() - g_start_tick;
    uint32_t remain_s = (elapsed >= TIME_LIMIT_MS) ? 0U : (TIME_LIMIT_MS - elapsed) / 1000U;

    snprintf(buf, sizeof(buf), "T:%02lu", (unsigned long)remain_s);
    LCD_printString(buf, 6, 6, COLOUR_HUD_TEXT, 1);

    snprintf(buf, sizeof(buf), "S:%d", g_score);
    LCD_printString(buf, 72, 6, COLOUR_HUD_TEXT, 1);

    LCD_printString("BT2 MAP", 170, 6, COLOUR_HUD_TEXT, 1);
}

/* Reset all gameplay state before a new run starts. */
void LizardGame_Init(void) {
    memset(&g_lizard, 0, sizeof(g_lizard));
    BuildWorld();

    g_lizard.body = MakeRect(78, 852, PLAYER_W, PLAYER_H);
    g_lizard.facing = FACE_RIGHT;
    g_lizard.anim_state = LIZARD_IDLE;
    g_lizard.anim_toggle = false;
    g_lizard.last_anim_tick = Timer_GetTick();

    g_score = 0;
    g_game_over = false;
    g_win = false;
    g_death_reason = LIZARD_DEATH_NONE;
    g_start_tick = Timer_GetTick();
    g_last_falcon_tick = g_start_tick;
    g_falcon_state = FALCON_NORTH;

    Camera_Follow(PlayerCenterX(), PlayerCenterY(), MAP_W, MAP_H);
}

/* Update one gameplay frame: player movement, camera, falcon, coins, and end states. */
void LizardGame_Update(int8_t move_x, int8_t move_y, bool moving) {
    if (g_game_over || g_win) {
        return;
    }

    UpdateFacing(move_x, move_y);
    UpdateAnimation(moving);
    TryMovePlayer(move_x, move_y, moving);
    UpdateFalcon();
    CheckCoinCollection();
    CheckFailureAndWin();
    Camera_Follow(PlayerCenterX(), PlayerCenterY(), MAP_W, MAP_H);
}

/* Draw the complete game frame into the LCD buffer. */
void LizardGame_Draw(void) {
    DrawLandBackground();       /* Yellow ground background with grain texture. */
    DrawWorldBorder();

    if (Camera_IsRectVisible(g_start_zone.x, g_start_zone.y, g_start_zone.w, g_start_zone.h)) {
        int16_t sx, sy;
        Camera_WorldToScreen(g_start_zone.x, g_start_zone.y, &sx, &sy);
        DrawRectScreenClipped(sx, sy, g_start_zone.w, g_start_zone.h, COLOUR_START, 0);
        if (sx >= -10 && sy >= -20 && sx < SCREEN_W - 40 && sy < SCREEN_H - 10) {
            int16_t tx = sx + 14;
            int16_t ty = sy + 28;
            if (tx >= 0 && ty >= 0) {
                LCD_printString("START", (uint16_t)tx, (uint16_t)ty, COLOUR_HUD_TEXT, 1);
            }
        }
    }

    DrawStyledWorldGeometry();

    DrawCoins();
    DrawBushes(false);
    DrawHome();
    DrawFalconFOV();
    DrawLizard();
    DrawBushes(true);   /* If the lizard is inside a bush, draw the bush above it to show hiding. */
    DrawFalcon();
    DrawHUD();
}

/* Draw a scaled overview of the whole world in the corner of the LCD. */
void LizardGame_DrawMinimap(void) {
    const int mm_x = 156;
    const int mm_y = 28;
    const int mm_w = 78;
    const int mm_h = 78;

    LCD_Draw_Rect(mm_x - 2, mm_y - 2, mm_w + 4, mm_h + 4, 1, 1);
    LCD_Draw_Rect(mm_x, mm_y, mm_w, mm_h, COLOUR_LAND, 1);

    for (int i = 0; i < WALL_COUNT; ++i) {
        int x = mm_x + (g_walls[i].x * mm_w) / MAP_W;
        int y = mm_y + (g_walls[i].y * mm_h) / MAP_H;
        int w = ((int)g_walls[i].w * mm_w) / MAP_W;
        int h = ((int)g_walls[i].h * mm_h) / MAP_H;
        if (w < 2) w = 2;
        if (h < 2) h = 2;
        LCD_Draw_Rect(x, y, (uint16_t)w, (uint16_t)h, COLOUR_WALL, 1);
    }

    for (int i = 0; i < STREAM_COUNT; ++i) {
        int x = mm_x + (g_streams[i].x * mm_w) / MAP_W;
        int y = mm_y + (g_streams[i].y * mm_h) / MAP_H;
        int w = ((int)g_streams[i].w * mm_w) / MAP_W;
        int h = ((int)g_streams[i].h * mm_h) / MAP_H;
        if (w < 2) w = 2;
        if (h < 2) h = 2;
        LCD_Draw_Rect(x, y, (uint16_t)w, (uint16_t)h, COLOUR_STREAM, 1);
    }

    for (int i = 0; i < TRAP_COUNT; ++i) {
        int x = mm_x + (g_traps[i].x * mm_w) / MAP_W;
        int y = mm_y + (g_traps[i].y * mm_h) / MAP_H;
        int w = ((int)g_traps[i].w * mm_w) / MAP_W;
        int h = ((int)g_traps[i].h * mm_h) / MAP_H;
        if (w < 2) w = 2;
        if (h < 2) h = 2;
        LCD_Draw_Rect(x, y, (uint16_t)w, (uint16_t)h, COLOUR_TRAP, 1);
    }

    for (int i = 0; i < BUSH_COUNT; ++i) {
        int x = mm_x + (g_bushes[i].x * mm_w) / MAP_W;
        int y = mm_y + (g_bushes[i].y * mm_h) / MAP_H;
        int w = ((int)g_bushes[i].w * mm_w) / MAP_W;
        int h = ((int)g_bushes[i].h * mm_h) / MAP_H;
        if (w < 2) w = 2;
        if (h < 2) h = 2;
        LCD_Draw_Rect(x, y, (uint16_t)w, (uint16_t)h, COLOUR_BUSH, 1);
    }

    for (int i = 0; i < COIN_COUNT; ++i) {
        if (g_coins[i].collected) continue;
        int x = mm_x + (g_coins[i].rect.x * mm_w) / MAP_W;
        int y = mm_y + (g_coins[i].rect.y * mm_h) / MAP_H;
        LCD_Draw_Rect(x, y, 2, 2, COLOUR_COIN, 1);
    }

    {
        int x = mm_x + (g_home.x * mm_w) / MAP_W;
        int y = mm_y + (g_home.y * mm_h) / MAP_H;
        int w = ((int)g_home.w * mm_w) / MAP_W;
        int h = ((int)g_home.h * mm_h) / MAP_H;
        if (w < 3) w = 3;
        if (h < 3) h = 3;
        LCD_Draw_Rect(x, y, (uint16_t)w, (uint16_t)h, COLOUR_HOME, 1);
    }

    {
        int px = mm_x + (PlayerCenterX() * mm_w) / MAP_W;
        int py = mm_y + (PlayerCenterY() * mm_h) / MAP_H;
        LCD_Draw_Circle(px, py, 2, COLOUR_HUD_TEXT, 1);
    }
}

bool LizardGame_IsGameOver(void) {
    return g_game_over;
}

bool LizardGame_IsWin(void) {
    return g_win;
}

int LizardGame_GetScore(void) {
    return g_score;
}

uint8_t LizardGame_GetRemainingSeconds(void) {
    uint32_t elapsed = Timer_GetTick() - g_start_tick;
    uint32_t remain_s = (elapsed >= TIME_LIMIT_MS) ? 0U : (TIME_LIMIT_MS - elapsed + 999U) / 1000U;
    if (remain_s > 99U) remain_s = 99U;
    return (uint8_t)remain_s;
}

LizardDeathReason LizardGame_GetDeathReason(void) {
    return g_death_reason;
}
