#include "Game_2.h"
#include "InputHandler.h"
#include "Menu.h"
#include "LCD.h"
#include "Buzzer.h"
#include "Joystick.h"
#include "Utils.h"
#include "stm32l4xx_hal.h"

#include <stdio.h>
#include <math.h>
#include <string.h>

extern ST7789V2_cfg_t cfg0;
extern Buzzer_cfg_t buzzer_cfg;
extern Joystick_cfg_t joystick_cfg;
extern Joystick_t joystick_data;

/* =========================================================
 * Lizard Hunt - Game 2 (Version 3)
 * Controls:
 *   Joystick : aim tongue direction continuously
 *   BT2      : normal attack
 *   BT3      : return to menu
 *   BTN4     : activate frenzy mode when charge is full
 * ========================================================= */

#define SCREEN_W                240
#define SCREEN_H                240
#define GAME2_FRAME_MS          35      /* ~28 FPS */

#define HEAD_X                  120
#define HEAD_Y                  212

#define TONGUE_SPEED_EXTEND     20
#define TONGUE_SPEED_RETRACT    22
#define TONGUE_MAX_LEN          170
#define TONGUE_HIT_RADIUS       7.0f

#define MAX_INSECTS             3

#define INSECT_MIN_SPEED        1.6f
#define INSECT_MAX_SPEED        3.3f

#define GOOD_INSECT_WEIGHT      4
#define POISON_INSECT_WEIGHT    1

#define START_LIVES             3

#define AIM_LIMIT_DEG           75.0f
#define AIM_CENTER_DEG          90.0f   /* straight up */

/* frenzy / charge system */
#define CHARGE_MAX                  100
#define CHARGE_PER_HIT              5
#define FRENZY_DRAIN_STEP           10
#define FRENZY_DRAIN_INTERVAL_MS    500

/* colour indices */
#define COL_BG                  0
#define COL_TEXT                1
#define COL_UI                  13
#define COL_HEAD                3
#define COL_TONGUE              2
#define COL_HEART               2
#define COL_LADYBUG             2
#define COL_MOSQUITO            1
#define COL_WORM                7
#define COL_POISON              13
#define COL_POISON_CLOUD        14
#define COL_WARNING             2
#define COL_CHARGE_FILL         6
#define COL_CHARGE_BG           8

typedef enum {
    INSECT_LADYBUG = 0,
    INSECT_MOSQUITO,
    INSECT_WORM,
    INSECT_SCORPION,
    INSECT_SPIDER
} InsectType;

typedef struct {
    uint8_t active;
    uint8_t retracting;
    float angle_deg;
    float length;
} Tongue_t;

typedef struct {
    uint8_t active;
    InsectType type;
    float x;
    float y;
    float vx;
    uint8_t from_left;
} Insect_t;

/* ---------------- State ---------------- */
static Tongue_t tongue;
static Insect_t insects[MAX_INSECTS];
static uint16_t score;
static uint8_t lives;
static float aim_angle_deg;
static int16_t head_turn_x;
static int16_t head_turn_y;
static uint8_t tail_phase;

static uint8_t charge_percent;
static uint8_t frenzy_active;
static uint32_t frenzy_last_drain_ms;
static uint8_t ui_blink;

/* ---------------- Helpers ---------------- */
static float DegToRad(float deg)
{
    return deg * 3.14159265f / 180.0f;
}

static uint8_t IsPoisonInsect(InsectType type)
{
    return (type == INSECT_SCORPION || type == INSECT_SPIDER);
}

static int16_t GetInsectWidth(InsectType type)
{
    switch (type) {
    case INSECT_MOSQUITO: return 14;
    case INSECT_WORM:     return 15;
    case INSECT_SCORPION: return 15;
    case INSECT_LADYBUG:
    case INSECT_SPIDER:
    default:              return 12;
    }
}

static int16_t GetInsectHeight(InsectType type)
{
    switch (type) {
    case INSECT_MOSQUITO: return 8;
    case INSECT_WORM:     return 6;
    case INSECT_SCORPION: return 11;
    case INSECT_LADYBUG:
    case INSECT_SPIDER:
    default:              return 12;
    }
}

static void DrawFilledRect(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t colour)
{
    if (w <= 0 || h <= 0) return;
    if (x >= SCREEN_W || y >= SCREEN_H) return;
    if (x + w <= 0 || y + h <= 0) return;

    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > SCREEN_W) w = SCREEN_W - x;
    if (y + h > SCREEN_H) h = SCREEN_H - y;
    if (w <= 0 || h <= 0) return;

    LCD_Draw_Rect((uint16_t)x, (uint16_t)y, (uint16_t)w, (uint16_t)h, colour, 1);
}

static void DrawFilledCircle(int16_t cx, int16_t cy, int16_t r, uint8_t colour)
{
    for (int16_t dy = -r; dy <= r; dy++) {
        for (int16_t dx = -r; dx <= r; dx++) {
            if ((dx * dx + dy * dy) <= (r * r)) {
                int16_t px = cx + dx;
                int16_t py = cy + dy;
                if (px >= 0 && px < SCREEN_W && py >= 0 && py < SCREEN_H) {
                    LCD_Set_Pixel((uint16_t)px, (uint16_t)py, colour);
                }
            }
        }
    }
}

static void DrawSpriteMono(int16_t x0, int16_t y0,
                           const uint16_t *rows,
                           uint8_t width,
                           uint8_t height,
                           uint8_t colour)
{
    for (uint8_t y = 0; y < height; y++) {
        uint16_t row = rows[y];
        for (uint8_t x = 0; x < width; x++) {
            uint16_t mask = (uint16_t)(1U << (width - 1U - x));
            if (row & mask) {
                int16_t px = x0 + x;
                int16_t py = y0 + y;
                if (px >= 0 && px < SCREEN_W && py >= 0 && py < SCREEN_H) {
                    LCD_Set_Pixel((uint16_t)px, (uint16_t)py, colour);
                }
            }
        }
    }
}

static void DrawRoundedLimb(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t colour)
{
    DrawFilledRect(x, y, w, h, colour);
    DrawFilledCircle(x, y + h / 2, h / 2, colour);
    DrawFilledCircle(x + w - 1, y + h / 2, h / 2, colour);
}

static void DrawToeSet(int16_t base_x, int16_t base_y, int8_t dir, uint8_t colour)
{
    LCD_Draw_Line((uint16_t)base_x, (uint16_t)base_y,
                  (uint16_t)(base_x + 4 * dir), (uint16_t)(base_y + 1), colour);
    LCD_Draw_Line((uint16_t)base_x, (uint16_t)base_y,
                  (uint16_t)(base_x + 5 * dir), (uint16_t)(base_y + 4), colour);
    LCD_Draw_Line((uint16_t)base_x, (uint16_t)base_y,
                  (uint16_t)(base_x + 3 * dir), (uint16_t)(base_y + 6), colour);
}

static void DrawPoisonCloud(int16_t x, int16_t y)
{
    DrawFilledCircle(x - 3, y + 1, 3, COL_POISON_CLOUD);
    DrawFilledCircle(x + 2, y - 1, 3, COL_POISON_CLOUD);
    DrawFilledCircle(x + 6, y + 2, 2, COL_POISON_CLOUD);
}

static void DrawTailWave(int16_t start_x, int16_t start_y, uint8_t colour)
{
    int8_t sway1 = 0;
    int8_t sway2 = 0;

    switch (tail_phase & 0x03) {
    case 0:
        sway1 = -1; sway2 = -2;
        break;
    case 1:
        sway1 = 0; sway2 = -1;
        break;
    case 2:
        sway1 = 1; sway2 = 1;
        break;
    default:
        sway1 = 0; sway2 = 2;
        break;
    }

    LCD_Draw_Line((uint16_t)start_x, (uint16_t)start_y,
                  (uint16_t)(start_x + sway1), (uint16_t)(start_y + 6), colour);
    LCD_Draw_Line((uint16_t)(start_x + sway1), (uint16_t)(start_y + 6),
                  (uint16_t)(start_x + sway2), (uint16_t)(start_y + 12), colour);
    LCD_Draw_Line((uint16_t)(start_x + sway2), (uint16_t)(start_y + 12),
                  (uint16_t)(start_x + sway1), (uint16_t)(start_y + 18), colour);
}

static void DrawLizardShadow(void)
{
    DrawRoundedLimb(HEAD_X - 8, 220, 16, 2, COL_UI);
}

static void DrawFrenzyBorder(void)
{
    if (!frenzy_active || !ui_blink) {
        return;
    }

    LCD_Draw_Rect(0, 0, SCREEN_W, SCREEN_H, COL_WARNING, 0);
    LCD_Draw_Rect(2, 2, SCREEN_W - 4, SCREEN_H - 4, COL_WARNING, 0);
}

static void DrawLizardHead(void)
{
    int16_t hx = HEAD_X + head_turn_x;
    int16_t hy = HEAD_Y + head_turn_y;

    /* tail */
    DrawTailWave(HEAD_X - 1, HEAD_Y + 2, COL_HEAD);

    /* slim curved body */
    DrawFilledCircle(HEAD_X, HEAD_Y - 5, 4, COL_HEAD);
    DrawFilledCircle(HEAD_X + 1, HEAD_Y - 11, 4, COL_HEAD);
    DrawFilledCircle(HEAD_X + 2, HEAD_Y - 16, 3, COL_HEAD);

    /* simple spine highlights */
    LCD_Draw_Line((uint16_t)(HEAD_X + 2), (uint16_t)(HEAD_Y - 18),
                  (uint16_t)(HEAD_X + 4), (uint16_t)(HEAD_Y - 22), COL_TEXT);
    LCD_Draw_Line((uint16_t)(HEAD_X + 1), (uint16_t)(HEAD_Y - 13),
                  (uint16_t)(HEAD_X + 3), (uint16_t)(HEAD_Y - 17), COL_TEXT);

    /* front legs */
    LCD_Draw_Line((uint16_t)(HEAD_X - 1), (uint16_t)(HEAD_Y - 12),
                  (uint16_t)(HEAD_X - 8), (uint16_t)(HEAD_Y - 7), COL_HEAD);
    LCD_Draw_Line((uint16_t)(HEAD_X + 3), (uint16_t)(HEAD_Y - 11),
                  (uint16_t)(HEAD_X + 10), (uint16_t)(HEAD_Y - 7), COL_HEAD);
    DrawToeSet(HEAD_X - 8, HEAD_Y - 7, -1, COL_HEAD);
    DrawToeSet(HEAD_X + 10, HEAD_Y - 7, 1, COL_HEAD);

    /* rear legs */
    LCD_Draw_Line((uint16_t)(HEAD_X - 2), (uint16_t)(HEAD_Y - 3),
                  (uint16_t)(HEAD_X - 9), (uint16_t)(HEAD_Y + 3), COL_HEAD);
    LCD_Draw_Line((uint16_t)(HEAD_X + 2), (uint16_t)(HEAD_Y - 2),
                  (uint16_t)(HEAD_X + 9), (uint16_t)(HEAD_Y + 3), COL_HEAD);
    DrawToeSet(HEAD_X - 9, HEAD_Y + 3, -1, COL_HEAD);
    DrawToeSet(HEAD_X + 9, HEAD_Y + 3, 1, COL_HEAD);

    /* neck */
    LCD_Draw_Line((uint16_t)(HEAD_X + 2), (uint16_t)(HEAD_Y - 18),
                  (uint16_t)hx, (uint16_t)(hy - 22), COL_HEAD);

    /* gecko-like head */
    DrawFilledCircle(hx, hy - 25, 4, COL_HEAD);
    DrawFilledRect(hx - 1, hy - 30, 3, 4, COL_HEAD);

    /* eyes */
    DrawFilledRect(hx - 2, hy - 26, 1, 1, COL_TEXT);
    DrawFilledRect(hx + 1, hy - 26, 1, 1, COL_TEXT);

    /* nose and mouth */
    DrawFilledRect(hx, hy - 30, 1, 1, COL_TEXT);
    LCD_Draw_Line((uint16_t)(hx - 2), (uint16_t)(hy - 22),
                  (uint16_t)(hx + 2), (uint16_t)(hy - 22), COL_TEXT);
}

static void DrawTongue(void)
{
    float rad = DegToRad(tongue.angle_deg);
    int16_t tongue_x0 = HEAD_X + head_turn_x;
    int16_t tongue_y0 = HEAD_Y - 30 + head_turn_y;
    int16_t x2 = (int16_t)(tongue_x0 + tongue.length * cosf(rad));
    int16_t y2 = (int16_t)(tongue_y0 - tongue.length * sinf(rad));

    LCD_Draw_Line((uint16_t)tongue_x0, (uint16_t)tongue_y0, (uint16_t)x2, (uint16_t)y2, COL_TONGUE);
    LCD_Draw_Line((uint16_t)tongue_x0 + 1, (uint16_t)tongue_y0, (uint16_t)x2 + 1, (uint16_t)y2, COL_TONGUE);
}

static void DrawAimGuide(void)
{
    float rad = DegToRad(aim_angle_deg);
    int16_t guide_x0 = HEAD_X + head_turn_x;
    int16_t guide_y0 = HEAD_Y - 30 + head_turn_y;
    int16_t x2 = (int16_t)(guide_x0 + 22.0f * cosf(rad));
    int16_t y2 = (int16_t)(guide_y0 - 22.0f * sinf(rad));
    LCD_Draw_Line((uint16_t)guide_x0, (uint16_t)guide_y0, (uint16_t)x2, (uint16_t)y2, COL_UI);
}

static void DrawSingleInsect(const Insect_t *ins)
{
    int16_t x = (int16_t)(ins->x);
    int16_t y = (int16_t)(ins->y);

    switch (ins->type) {
    case INSECT_LADYBUG:
        DrawFilledCircle(x + 6, y + 6, 6, COL_LADYBUG);
        DrawFilledRect(x + 5, y + 1, 2, 10, COL_TEXT);
        DrawFilledRect(x + 2, y + 4, 1, 1, COL_TEXT);
        DrawFilledRect(x + 9, y + 4, 1, 1, COL_TEXT);
        DrawFilledRect(x + 2, y + 8, 1, 1, COL_TEXT);
        DrawFilledRect(x + 9, y + 8, 1, 1, COL_TEXT);
        break;

    case INSECT_MOSQUITO:
        DrawFilledRect(x + 3, y + 3, 8, 2, COL_MOSQUITO);
        DrawFilledRect(x + 5, y + 5, 3, 2, COL_MOSQUITO);
        DrawFilledRect(x + 1, y + 1, 3, 2, COL_MOSQUITO);
        DrawFilledRect(x + 9, y + 1, 3, 2, COL_MOSQUITO);
        LCD_Draw_Line((uint16_t)(x + 3), (uint16_t)(y + 5), (uint16_t)x, (uint16_t)(y + 8), COL_MOSQUITO);
        LCD_Draw_Line((uint16_t)(x + 11), (uint16_t)(y + 5), (uint16_t)(x + 14), (uint16_t)(y + 8), COL_MOSQUITO);
        LCD_Draw_Line((uint16_t)(x + 7), (uint16_t)(y + 5), (uint16_t)(x + 7), (uint16_t)(y + 9), COL_MOSQUITO);
        break;

    case INSECT_WORM:
        DrawFilledRect(x + 1, y + 3, 14, 2, COL_WORM);
        DrawFilledRect(x + 0, y + 4, 3, 2, COL_WORM);
        DrawFilledRect(x + 4, y + 2, 3, 2, COL_WORM);
        DrawFilledRect(x + 8, y + 4, 3, 2, COL_WORM);
        DrawFilledRect(x + 12, y + 3, 3, 2, COL_WORM);
        break;

    case INSECT_SCORPION:
        DrawPoisonCloud(x + 8, y - 3);
        DrawPoisonCloud(x + 4, y + 6);
        DrawFilledRect(x + 3, y + 3, 9, 5, COL_POISON);
        DrawFilledRect(x + 11, y + 1, 2, 3, COL_POISON);
        DrawFilledRect(x + 12, y + 0, 2, 2, COL_POISON);
        LCD_Draw_Line((uint16_t)(x + 13), (uint16_t)(y + 1), (uint16_t)(x + 15), (uint16_t)(y - 2), COL_WARNING);
        LCD_Draw_Line((uint16_t)(x + 15), (uint16_t)(y - 2), (uint16_t)(x + 13), (uint16_t)(y - 4), COL_WARNING);
        LCD_Draw_Line((uint16_t)(x + 3), (uint16_t)(y + 8), (uint16_t)(x + 1), (uint16_t)(y + 11), COL_POISON);
        LCD_Draw_Line((uint16_t)(x + 7), (uint16_t)(y + 8), (uint16_t)(x + 5), (uint16_t)(y + 11), COL_POISON);
        LCD_Draw_Line((uint16_t)(x + 11), (uint16_t)(y + 8), (uint16_t)(x + 13), (uint16_t)(y + 11), COL_POISON);
        DrawFilledRect(x + 5, y + 4, 1, 1, COL_WARNING);
        DrawFilledRect(x + 8, y + 4, 1, 1, COL_WARNING);
        break;

    case INSECT_SPIDER:
    default:
        DrawPoisonCloud(x + 8, y - 2);
        DrawPoisonCloud(x + 5, y + 7);
        DrawFilledCircle(x + 6, y + 6, 5, COL_POISON);
        DrawFilledCircle(x + 6, y + 2, 3, COL_POISON);
        LCD_Draw_Line((uint16_t)(x + 2), (uint16_t)(y + 3), (uint16_t)(x - 2), (uint16_t)(y + 1), COL_POISON);
        LCD_Draw_Line((uint16_t)(x + 2), (uint16_t)(y + 5), (uint16_t)(x - 2), (uint16_t)(y + 5), COL_POISON);
        LCD_Draw_Line((uint16_t)(x + 2), (uint16_t)(y + 7), (uint16_t)(x - 2), (uint16_t)(y + 10), COL_POISON);
        LCD_Draw_Line((uint16_t)(x + 10), (uint16_t)(y + 3), (uint16_t)(x + 14), (uint16_t)(y + 1), COL_POISON);
        LCD_Draw_Line((uint16_t)(x + 10), (uint16_t)(y + 5), (uint16_t)(x + 14), (uint16_t)(y + 5), COL_POISON);
        LCD_Draw_Line((uint16_t)(x + 10), (uint16_t)(y + 7), (uint16_t)(x + 14), (uint16_t)(y + 10), COL_POISON);
        DrawFilledRect(x + 4, y + 1, 1, 1, COL_WARNING);
        DrawFilledRect(x + 8, y + 1, 1, 1, COL_WARNING);
        break;
    }
}

static void DrawHeart(int16_t x, int16_t y, uint8_t filled)
{
    uint8_t colour = filled ? COL_HEART : COL_UI;

    DrawFilledCircle(x + 3, y + 3, 3, colour);
    DrawFilledCircle(x + 9, y + 3, 3, colour);
    DrawFilledRect(x + 2, y + 4, 8, 3, colour);

    DrawFilledRect(x + 3, y + 6, 6, 3, colour);
    DrawFilledRect(x + 4, y + 9, 4, 2, colour);
    DrawFilledRect(x + 5, y + 11, 2, 2, colour);
}

static void DrawChargeBar(void)
{
    int16_t bar_x = 82;
    int16_t bar_y = 8;
    int16_t bar_w = 84;
    int16_t bar_h = 10;
    int16_t fill_w = (int16_t)((bar_w - 2) * charge_percent / CHARGE_MAX);
    uint8_t border_colour = COL_TEXT;

    if (charge_percent >= CHARGE_MAX && !frenzy_active && ui_blink) {
        border_colour = COL_WARNING;
    }
    if (frenzy_active) {
        border_colour = COL_WARNING;
    }

    DrawFilledRect(bar_x, bar_y, bar_w, bar_h, COL_CHARGE_BG);
    DrawFilledRect(bar_x + 1, bar_y + 1, fill_w, bar_h - 2, frenzy_active ? COL_WARNING : COL_CHARGE_FILL);
    LCD_Draw_Rect((uint16_t)bar_x, (uint16_t)bar_y, (uint16_t)bar_w, (uint16_t)bar_h, border_colour, 0);

    if (frenzy_active) {
        LCD_printString("RAGE", 170, 9, COL_WARNING, 1);
    } else if (charge_percent >= CHARGE_MAX && ui_blink) {
        LCD_printString("BTN4 READY", 90, 22, COL_WARNING, 1);
    }
}

static void DrawHUD(void)
{
    char buf[32];

    snprintf(buf, sizeof(buf), "Score:%u", score);
    LCD_printString(buf, 8, 9, COL_TEXT, 1);

    DrawChargeBar();

    for (uint8_t i = 0; i < START_LIVES; i++) {
        DrawHeart((int16_t)(186 + i * 16), 8, (i < lives));
    }

    LCD_Draw_Line(0, 226, 239, 226, COL_UI);
}

static void RenderGame(void)
{
    LCD_Fill_Buffer(COL_BG);

    DrawHUD();

    for (uint8_t i = 0; i < MAX_INSECTS; i++) {
        if (insects[i].active) {
            DrawSingleInsect(&insects[i]);
        }
    }

    DrawAimGuide();
    if (tongue.active && tongue.length > 0.0f) {
        DrawTongue();
    }
    DrawLizardShadow();
    DrawLizardHead();
    DrawFrenzyBorder();

    LCD_Refresh(&cfg0);
}

static InsectType RandomInsectType(void)
{
    uint16_t r = Random_U16(GOOD_INSECT_WEIGHT + POISON_INSECT_WEIGHT);
    if (r < POISON_INSECT_WEIGHT) {
        return (Random_U16(2) == 0) ? INSECT_SCORPION : INSECT_SPIDER;
    }

    switch (Random_U16(3)) {
    case 0:  return INSECT_LADYBUG;
    case 1:  return INSECT_MOSQUITO;
    default: return INSECT_WORM;
    }
}

static float RandomSpeed(void)
{
    uint16_t raw = Random_U16(1000);
    float t = (float)raw / 1000.0f;
    return INSECT_MIN_SPEED + t * (INSECT_MAX_SPEED - INSECT_MIN_SPEED);
}

static void RespawnInsect(uint8_t i)
{
    insects[i].active = 1;
    insects[i].type = RandomInsectType();
    insects[i].y = 40.0f + (float)Random_U16(130);
    insects[i].from_left = (uint8_t)Random_U16(2);

    if (insects[i].from_left) {
        insects[i].x = -18.0f;
        insects[i].vx = RandomSpeed();
    } else {
        insects[i].x = SCREEN_W + 18.0f;
        insects[i].vx = -RandomSpeed();
    }
}

static void AddCharge(uint8_t amount)
{
    if (frenzy_active) {
        return;
    }

    if (charge_percent < CHARGE_MAX) {
        uint16_t new_charge = (uint16_t)charge_percent + amount;
        if (new_charge > CHARGE_MAX) {
            new_charge = CHARGE_MAX;
        }
        charge_percent = (uint8_t)new_charge;
    }
}

static void TryStartFrenzy(void)
{
    if (!frenzy_active && charge_percent >= CHARGE_MAX && current_input.btn4_pressed) {
        frenzy_active = 1;
        frenzy_last_drain_ms = HAL_GetTick();
        tongue.active = 1;
        tongue.retracting = 0;
        tongue.length = TONGUE_MAX_LEN;
        tongue.angle_deg = aim_angle_deg;
        buzzer_tone(&buzzer_cfg, 1800, 40);
    }
}

static void UpdateFrenzy(void)
{
    if (!frenzy_active) {
        return;
    }

    uint32_t now = HAL_GetTick();

    while ((now - frenzy_last_drain_ms) >= FRENZY_DRAIN_INTERVAL_MS) {
        frenzy_last_drain_ms += FRENZY_DRAIN_INTERVAL_MS;

        if (charge_percent > FRENZY_DRAIN_STEP) {
            charge_percent -= FRENZY_DRAIN_STEP;
        } else {
            charge_percent = 0;
            frenzy_active = 0;
            tongue.active = 0;
            tongue.retracting = 0;
            tongue.length = 0.0f;
            buzzer_off(&buzzer_cfg);
            break;
        }
    }
}

static void InitGame(void)
{
    score = 0;
    lives = START_LIVES;

    aim_angle_deg = AIM_CENTER_DEG;
    head_turn_x = 0;
    head_turn_y = 0;
    tail_phase = 0;

    charge_percent = 0;
    frenzy_active = 0;
    frenzy_last_drain_ms = 0;
    ui_blink = 0;

    tongue.active = 0;
    tongue.retracting = 0;
    tongue.angle_deg = aim_angle_deg;
    tongue.length = 0.0f;

    for (uint8_t i = 0; i < MAX_INSECTS; i++) {
        RespawnInsect(i);
    }

    buzzer_tone(&buzzer_cfg, 1200, 20);
    HAL_Delay(40);
    buzzer_off(&buzzer_cfg);
}

static void UpdateAimAngle(void)
{
    if (joystick_data.angle < 0.0f) {
        head_turn_x = 0;
        head_turn_y = 0;
        return;
    }

    float joy_angle = joystick_data.angle;
    float converted_angle = 90.0f - joy_angle;
    if (converted_angle < 0.0f) {
        converted_angle += 360.0f;
    }

    if (converted_angle >= 15.0f && converted_angle <= 165.0f) {
        aim_angle_deg = converted_angle;
    } else {
        float dist_to_15 = fabsf(converted_angle - 15.0f);
        float dist_to_165 = fabsf(converted_angle - 165.0f);
        if (converted_angle > 180.0f) {
            dist_to_15 = fminf(fabsf(converted_angle - 15.0f), fabsf(converted_angle - 375.0f));
        }
        if (dist_to_15 < dist_to_165) {
            aim_angle_deg = 15.0f;
        } else {
            aim_angle_deg = 165.0f;
        }
    }

    head_turn_x = (int16_t)(3.0f * cosf(DegToRad(aim_angle_deg)));
    head_turn_y = (int16_t)(-1.0f * sinf(DegToRad(aim_angle_deg)));

    if (!tongue.active || frenzy_active) {
        tongue.angle_deg = aim_angle_deg;
    }
}

static void UpdateTongue(void)
{
    if (frenzy_active) {
        tongue.active = 1;
        tongue.retracting = 0;
        tongue.length = TONGUE_MAX_LEN;
        tongue.angle_deg = aim_angle_deg;
        return;
    }

    if (current_input.btn2_pressed && !tongue.active) {
        tongue.active = 1;
        tongue.retracting = 0;
        tongue.length = 0.0f;
        tongue.angle_deg = aim_angle_deg;
        buzzer_tone(&buzzer_cfg, 1500, 15);
    }

    if (!tongue.active) {
        return;
    }

    if (!tongue.retracting) {
        tongue.length += (float)TONGUE_SPEED_EXTEND;
        if (tongue.length >= TONGUE_MAX_LEN) {
            tongue.length = TONGUE_MAX_LEN;
            tongue.retracting = 1;
        }
    } else {
        tongue.length -= (float)TONGUE_SPEED_RETRACT;
        if (tongue.length <= 0.0f) {
            tongue.length = 0.0f;
            tongue.active = 0;
            tongue.retracting = 0;
            tongue.angle_deg = aim_angle_deg;
            buzzer_off(&buzzer_cfg);
        }
    }
}

static void UpdateInsects(void)
{
    for (uint8_t i = 0; i < MAX_INSECTS; i++) {
        if (!insects[i].active) {
            RespawnInsect(i);
            continue;
        }

        insects[i].x += insects[i].vx;

        if (insects[i].vx > 0.0f && insects[i].x > SCREEN_W + 20.0f) {
            RespawnInsect(i);
        } else if (insects[i].vx < 0.0f && insects[i].x < -20.0f) {
            RespawnInsect(i);
        }
    }
}

static float DistancePointToSegment(float px, float py,
                                    float x1, float y1,
                                    float x2, float y2)
{
    float vx = x2 - x1;
    float vy = y2 - y1;
    float wx = px - x1;
    float wy = py - y1;

    float c1 = vx * wx + vy * wy;
    if (c1 <= 0.0f) {
        float dx = px - x1;
        float dy = py - y1;
        return sqrtf(dx * dx + dy * dy);
    }

    float c2 = vx * vx + vy * vy;
    if (c2 <= c1) {
        float dx = px - x2;
        float dy = py - y2;
        return sqrtf(dx * dx + dy * dy);
    }

    float b = c1 / c2;
    float bx = x1 + b * vx;
    float by = y1 + b * vy;
    float dx = px - bx;
    float dy = py - by;
    return sqrtf(dx * dx + dy * dy);
}

static void CheckHits(void)
{
    if (!tongue.active || tongue.length <= 0.0f) {
        return;
    }

    float rad = DegToRad(tongue.angle_deg);
    float x1 = (float)(HEAD_X + head_turn_x);
    float y1 = (float)(HEAD_Y - 30 + head_turn_y);
    float x2 = x1 + tongue.length * cosf(rad);
    float y2 = y1 - tongue.length * sinf(rad);

    for (uint8_t i = 0; i < MAX_INSECTS; i++) {
        if (!insects[i].active) continue;

        float insect_w = (float)GetInsectWidth(insects[i].type);
        float insect_h = (float)GetInsectHeight(insects[i].type);
        float cx = insects[i].x + (insect_w / 2.0f);
        float cy = insects[i].y + (insect_h / 2.0f);

        float d = DistancePointToSegment(cx, cy, x1, y1, x2, y2);

        if (d <= TONGUE_HIT_RADIUS) {
            if (!IsPoisonInsect(insects[i].type)) {
                score++;
                buzzer_tone(&buzzer_cfg, 2100, 22);
            } else {
                if (!frenzy_active && lives > 0) {
                    lives--;
                }
                buzzer_tone(&buzzer_cfg, 350, 35);
            }

            AddCharge(CHARGE_PER_HIT);
            RespawnInsect(i);
        }
    }
}

static void ShowGameOver(void)
{
    char buf[32];

    LCD_Fill_Buffer(COL_BG);
    LCD_printString("GAME OVER", 70, 90, COL_WARNING, 2);

    snprintf(buf, sizeof(buf), "Score:%u", score);
    LCD_printString(buf, 78, 125, COL_TEXT, 2);

    LCD_printString("BT3: Menu", 78, 160, COL_UI, 1);
    LCD_Refresh(&cfg0);

    buzzer_tone(&buzzer_cfg, 300, 40);
    HAL_Delay(120);
    buzzer_off(&buzzer_cfg);

    while (1) {
        Input_Read();
        if (current_input.btn3_pressed) {
            break;
        }
        HAL_Delay(20);
    }
}

/* ---------------- Main entry ---------------- */
MenuState Game2_Run(void)
{
    InitGame();

    while (1) {
        uint32_t frame_start = HAL_GetTick();

        Input_Read();
        Joystick_Read(&joystick_cfg, &joystick_data);

        if (current_input.btn3_pressed) {
            buzzer_off(&buzzer_cfg);
            return MENU_STATE_HOME;
        }

        UpdateAimAngle();
        TryStartFrenzy();
        UpdateFrenzy();
        UpdateTongue();
        UpdateInsects();
        CheckHits();
        tail_phase = (uint8_t)((tail_phase + 1) & 0x03);
        ui_blink = (uint8_t)((HAL_GetTick() / 180U) & 0x01U);
        RenderGame();

        if (lives == 0) {
            ShowGameOver();
            buzzer_off(&buzzer_cfg);
            return MENU_STATE_HOME;
        }

        uint32_t elapsed = HAL_GetTick() - frame_start;
        if (elapsed < GAME2_FRAME_MS) {
            HAL_Delay(GAME2_FRAME_MS - elapsed);
        }
    }
}