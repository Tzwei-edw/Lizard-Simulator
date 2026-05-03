#include "Game_3.h"
#include "InputHandler.h"
#include "Menu.h"
#include "LCD.h"
#include "PWM.h"
#include "Buzzer.h"
#include "Joystick.h"
#include "adc.h"
#include "stm32l4xx_hal.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

extern ST7789V2_cfg_t cfg0;
extern PWM_cfg_t pwm_cfg;
extern Buzzer_cfg_t buzzer_cfg;
extern Joystick_cfg_t joystick_cfg;
extern Joystick_t joystick_data;

#define FRAME_TIME_MS       30
#define MAX_MISSES          3

#define GROUND_Y            200
#define LEFT_MIN            5
#define LEFT_MAX            75
#define GAP_START           80
#define GAP_END             120
#define LIZARD_X_MIN        125
#define LIZARD_X_MAX        235
#define BIRD_X              100

#define GRAVITY             0.3f
#define ANGLE_MIN           0.0f
#define ANGLE_MAX           85.0f
#define ANGLE_STEP          3.0f
#define POS_STEP            2.0f
#define HIT_RADIUS          12
#define BIRD_HIT_RADIUS     10
#define BIRD_SPEED          1.44f

#define ANGLE_REPEAT_DELAY  4
#define POS_REPEAT_DELAY    3

#define HEART_ANIM_DURATION 15

#define ESCAPE_HEAD_TURN   6
#define ESCAPE_BODY_TURN   6
#define ESCAPE_FALL_FRAMES 10
#define ESCAPE_RUN_SPEED   4.0f

typedef enum {
    STATE_DIFF_SELECT,
    STATE_PLAYING,
    STATE_ESCAPE,
    STATE_GAME_OVER
} GameState;

typedef enum {
    ESCAPE_PHASE_HEAD,
    ESCAPE_PHASE_BODY,
    ESCAPE_PHASE_FALL,
    ESCAPE_PHASE_RUN
} EscapePhase;

typedef enum {
    BUG_BEETLE = 0,
    BUG_WORM,
    BUG_MOTH,
    BUG_TYPE_COUNT
} BugType;

static const char* bug_type_names[] = { "BEETLE", "WORM", "MOTH" };

typedef struct {
    const char* name;
    uint8_t     trail_frames;
    uint8_t     score_mult;
} GameDiffDef;

static const GameDiffDef diff_defs[] = {
    { "Newcomer", 17, 1 },
    { "Normal",   10, 2 },
    { "Hell",      3, 4 }
};
#define NUM_DIFFS 3

typedef struct {
    float x, y;
    float vx, vy;
    uint8_t active;
    BugType type;
} Bug_t;

typedef struct {
    float x, y;
    BugType wanted_type;
} Lizard_t;

static GameState game_state = STATE_DIFF_SELECT;
static uint8_t   selected_diff = 0;

static float slingshot_x;
static float slingshot_angle;
static Bug_t bug;
static Lizard_t lizard;
static uint8_t score;
static uint8_t misses;
static uint8_t success;
static BugType selected_bug_type = BUG_BEETLE;

static uint8_t slingshot_anim = 0;
#define ANIM_MAX 6

static uint8_t restart_hold = 0;

static uint16_t pot_value = 0;
static uint8_t  pot_level = 1;
static const float launch_speed[] = {4.5f, 6.0f, 8.5f};
static const char* force_names[] = {"Weakness", "Medium", "Strength"};

static uint8_t difficulty = 1;

static float bird_y = 100.0f;
static float bird_vy = BIRD_SPEED;
static uint8_t bird_move_timer = 0;

static uint8_t angle_repeat_cnt = 0;
static uint8_t pos_repeat_cnt = 0;

static uint8_t heart_state[3] = {0,0,0};
static uint8_t heart_timer[3] = {0,0,0};

static EscapePhase escape_phase;
static uint8_t escape_frame;
static float escape_lizard_y_start;

static uint8_t lizard_head_facing = 0;
static uint8_t lizard_body_facing = 0;

static uint32_t rand_seed = 12345;
static uint32_t my_rand(void) {
    rand_seed = rand_seed * 1103515245 + 12345;
    return (rand_seed >> 16) & 0x7FFF;
}

#define DEG2RAD 0.01745329252f

static void DrawGroundLeft(void) {
    LCD_Draw_Line(0, GROUND_Y, GAP_START, GROUND_Y, 12);
    LCD_Draw_Line(GAP_START, GROUND_Y, GAP_START, GROUND_Y+10, 12);
}
static void DrawGroundRight(void) {
    LCD_Draw_Line(GAP_END, GROUND_Y, 239, GROUND_Y, 12);
    LCD_Draw_Line(GAP_END, GROUND_Y, GAP_END, GROUND_Y+10, 12);
}
static void DrawPlatform(uint16_t x, uint16_t y) {
    LCD_Draw_Line(x - 12, y, x + 12, y, 12);
    LCD_Draw_Line(x - 10, y, x - 10, y + 3, 12);
    LCD_Draw_Line(x + 10, y, x + 10, y + 3, 12);
}

static const uint8_t heart_bmp[8] = { 0x18,0x3C,0x7E,0x7E,0x3C,0x18,0x08,0x00 };
static void DrawHeart(uint16_t x, uint16_t y, uint8_t state) {
    if (state == 2) return;
    for (int row = 0; row < 8; row++)
        for (int col = 0; col < 8; col++)
            if (heart_bmp[row] & (1 << (7 - col)))
                LCD_Set_Pixel(x + col, y + row, 2);
    if (state == 1) {
        LCD_Draw_Line(x + 2, y + 1, x + 5, y + 6, 0);
        LCD_Draw_Line(x + 1, y + 4, x + 6, y + 3, 0);
    }
}

static void DrawLizard(uint16_t x, uint16_t y, uint8_t color,
                       uint8_t head_facing_right, uint8_t body_facing_right) {
    int body_dir = body_facing_right ? -1 : 1;
    int head_dir = head_facing_right ? -1 : 1;

    for (int i = 0; i <= 12; i++) {
        int16_t bx = x + (i - 5) * body_dir;
        int16_t by = y + 2 + (i / 3);
        if (bx >= 0 && bx < 240 && by >= 0 && by < 240)
            LCD_Set_Pixel(bx, by, color);
    }
    LCD_Draw_Line(x + 8*body_dir, y+6, x+14*body_dir, y+10, color);
    LCD_Draw_Line(x + 14*body_dir, y+10, x+18*body_dir, y+8, color);

    LCD_Draw_Line(x, y, x - 10*head_dir, y-4, color);
    LCD_Draw_Line(x - 10*head_dir, y-4, x - 10*head_dir, y+4, color);
    LCD_Draw_Line(x - 10*head_dir, y+4, x, y, color);

    LCD_Draw_Circle(x - 7*head_dir, y-1, 2, 1, 1);
    LCD_Draw_Circle(x - 8*head_dir, y-2, 1, 0, 1);

    LCD_Draw_Line(x - 3*body_dir, y+4, x - 6*body_dir, y+8, color);
    LCD_Draw_Line(x - 6*body_dir, y+8, x - 8*body_dir, y+8, color);
    LCD_Draw_Line(x + 5*body_dir, y+6, x + 8*body_dir, y+10, color);
    LCD_Draw_Line(x + 8*body_dir, y+10, x + 10*body_dir, y+10, color);
}

static void DrawSlingshot(uint16_t x, uint16_t y, float angle_deg, uint8_t anim) {
    LCD_Draw_Line(x, y, x - 8, y - 12, 12);
    LCD_Draw_Line(x - 8, y - 12, x - 10, y - 16, 12);
    LCD_Draw_Line(x, y, x + 8, y - 12, 12);
    LCD_Draw_Line(x + 8, y - 12, x + 10, y - 16, 12);
    LCD_Draw_Line(x, y, x, y + 10, 12);
    LCD_Draw_Line(x - 2, y + 10, x + 2, y + 10, 12);

    float rad = angle_deg * DEG2RAD;
    float pocket_len = 10.0f + anim * 2.0f;
    int16_t px = (int16_t)(x - pocket_len * cosf(rad));
    int16_t py = (int16_t)(y - pocket_len * sinf(rad));

    LCD_Draw_Line(x - 10, y - 16, px, py, 13);
    LCD_Draw_Line(x + 10, y - 16, px, py, 13);
    LCD_Draw_Circle(px, py, 2, 1, 1);

    float speed = launch_speed[pot_level - 1];
    float vx = speed * cosf(rad);
    float vy = -speed * sinf(rad);
    float sim_x = px, sim_y = py, sim_vy = vy;
    uint8_t max_frames = diff_defs[selected_diff].trail_frames;
    for (int frame = 0; frame < max_frames; frame++) {
        sim_vy += GRAVITY;
        sim_x += vx;
        sim_y += sim_vy;
        if (sim_y >= GROUND_Y || sim_x > 240 || sim_x < 0) break;
        LCD_Set_Pixel((int16_t)sim_x, (int16_t)sim_y, 6);
    }
}

static void DrawBird(uint16_t x, uint16_t y) {
    LCD_Draw_Circle(x, y, 6, 6, 1);
    LCD_Set_Pixel(x + 4, y - 2, 0);
    LCD_Draw_Line(x - 3, y - 2, x - 6, y - 4, 6);
    LCD_Draw_Line(x + 3, y - 2, x + 6, y - 4, 6);
    LCD_Set_Pixel(x + 7, y - 1, 5);
}

static void DrawBug(uint16_t x, uint16_t y, BugType type) {
    if (x > 240 || y > 240) return;
    switch (type) {
        case BUG_BEETLE:
            LCD_Draw_Circle(x, y, 5, 2, 1);
            LCD_Draw_Line(x - 3, y - 4, x - 5, y - 6, 2);
            LCD_Draw_Line(x + 3, y - 4, x + 5, y - 6, 2);
            LCD_Draw_Circle(x - 2, y - 1, 1, 1, 1);
            LCD_Draw_Circle(x + 2, y - 1, 1, 1, 1);
            break;
        case BUG_WORM:
            LCD_Draw_Line(x - 4, y - 2, x, y + 1, 12);
            LCD_Draw_Line(x, y + 1, x + 4, y - 1, 12);
            LCD_Draw_Line(x + 4, y - 1, x + 7, y + 2, 12);
            LCD_Draw_Line(x + 7, y + 2, x + 9, y - 1, 12);
            break;
        case BUG_MOTH:
            LCD_Draw_Line(x, y, x - 6, y - 4, 1);
            LCD_Draw_Line(x - 6, y - 4, x - 2, y - 2, 1);
            LCD_Draw_Line(x, y, x + 6, y - 4, 1);
            LCD_Draw_Line(x + 6, y - 4, x + 2, y - 2, 1);
            LCD_Draw_Line(x - 1, y - 1, x - 5, y - 7, 1);
            LCD_Draw_Line(x + 1, y - 1, x + 5, y - 7, 1);
            LCD_Draw_Line(x, y - 2, x, y + 4, 1);
            LCD_Draw_Circle(x, y - 1, 1, 1, 1);
            break;
        default: break;
    }
}

static void DrawDiffSelect(void) {
    LCD_Fill_Buffer(0);
    LCD_printString("Select Difficulty", 30, 30, 1, 2);

    for (uint8_t i = 0; i < NUM_DIFFS; i++) {
        char buf[32];
        sprintf(buf, "%s", diff_defs[i].name);
        if (i == selected_diff)
            LCD_printString(">", 50, 80 + i * 30, 1, 2);
        LCD_printString(buf, 70, 80 + i * 30, 1, 2);
    }
    LCD_printString("Joystick: UP/DOWN", 10, 210, 1, 1);
    LCD_printString("BTN3: Confirm", 10, 225, 1, 1);
    LCD_Refresh(&cfg0);
}

static uint8_t RunDiffSelect(void) {
    selected_diff = 0;
    while (1) {
        DrawDiffSelect();
        HAL_Delay(50);
        Input_Read();
        Joystick_Read(&joystick_cfg, &joystick_data);

        static Direction last_dir = CENTRE;
        if (joystick_data.direction == N && last_dir != N) {
            if (selected_diff > 0) selected_diff--;
        } else if (joystick_data.direction == S && last_dir != S) {
            if (selected_diff < NUM_DIFFS - 1) selected_diff++;
        }
        last_dir = joystick_data.direction;

        if (current_input.btn3_pressed) {
            while (current_input.btn3_pressed) { Input_Read(); HAL_Delay(10); }
            return selected_diff;
        }
    }
}

static void UpdateDifficulty(void) {
    if (success <= 3) difficulty = 1;
    else if (success <= 7) difficulty = 2;
    else difficulty = 3;
}

static void SpawnLizard(void) {
    lizard.x = LIZARD_X_MIN + (my_rand() % (LIZARD_X_MAX - LIZARD_X_MIN));
    if (difficulty == 1) {
        lizard.y = GROUND_Y - 8;
    } else if (difficulty == 2) {
        lizard.y = GROUND_Y - 8 - (my_rand() % 60);
    } else {
        lizard.y = GROUND_Y - 8 - (my_rand() % 80);
    }
    lizard.wanted_type = (BugType)(my_rand() % BUG_TYPE_COUNT);
}

static void BreakHeart(void) {
    for (int i = 2; i >= 0; i--) {
        if (heart_state[i] == 0) {
            heart_state[i] = 1;
            heart_timer[i] = HEART_ANIM_DURATION;
            return;
        }
    }
}

static void ResetHearts(void) {
    for (int i = 0; i < 3; i++) {
        heart_state[i] = 0;
        heart_timer[i] = 0;
    }
}

static void Game3_Reset(void) {
    slingshot_x = 40.0f;
    slingshot_angle = 45.0f;
    bug.active = 0;
    score = 0;
    misses = 0;
    success = 0;
    difficulty = 1;
    game_state = STATE_PLAYING;
    slingshot_anim = 0;
    restart_hold = 10;
    angle_repeat_cnt = 0;
    pos_repeat_cnt = 0;
    ResetHearts();
    lizard_head_facing = 0;
    lizard_body_facing = 0;
    SpawnLizard();
    bird_y = 100.0f;
    bird_vy = BIRD_SPEED;
    bird_move_timer = 0;
    PWM_SetDuty(&pwm_cfg, 30);
}

static void PlayWinSound(void) {
    buzzer_tone(&buzzer_cfg, 1200, 50); HAL_Delay(80);
    buzzer_tone(&buzzer_cfg, 1600, 50); HAL_Delay(80);
    buzzer_off(&buzzer_cfg);
}

static void PlayLoseSound(void) {
    buzzer_tone(&buzzer_cfg, 500, 30); HAL_Delay(100);
    buzzer_tone(&buzzer_cfg, 400, 30); HAL_Delay(100);
    buzzer_tone(&buzzer_cfg, 300, 30); HAL_Delay(100);
    buzzer_tone(&buzzer_cfg, 200, 30); HAL_Delay(100);
    buzzer_off(&buzzer_cfg);
}

static void LaunchBug(void) {
    if (!bug.active && game_state == STATE_PLAYING && restart_hold == 0) {
        float rad = slingshot_angle * DEG2RAD;
        float speed = launch_speed[pot_level - 1];
        bug.vx = speed * cosf(rad);
        bug.vy = -speed * sinf(rad);
        float pocket_len = 10.0f + slingshot_anim * 2.0f;
        bug.x = slingshot_x - pocket_len * cosf(rad);
        bug.y = GROUND_Y - pocket_len * sinf(rad);
        bug.type = selected_bug_type;
        bug.active = 1;
        slingshot_anim = ANIM_MAX;
        buzzer_tone(&buzzer_cfg, 800, 30); HAL_Delay(30);
        buzzer_off(&buzzer_cfg);
    }
}

static void UpdateBird(void) {
    if (difficulty < 3) return;
    bird_y += bird_vy;
    bird_move_timer++;
    if (bird_move_timer >= 10) { bird_move_timer = 0; if (my_rand() % 3 == 0) bird_vy = -bird_vy; }
    if (bird_y < 30) { bird_y = 30; bird_vy = BIRD_SPEED; }
    if (bird_y > GROUND_Y - 10) { bird_y = GROUND_Y - 10; bird_vy = -BIRD_SPEED; }
}

static void StartEscape(void) {
    game_state = STATE_ESCAPE;
    escape_phase = ESCAPE_PHASE_HEAD;
    escape_frame = 0;
    escape_lizard_y_start = lizard.y;
    PlayLoseSound();
}

static uint8_t UpdateEscape(void) {
    escape_frame++;
    switch (escape_phase) {
        case ESCAPE_PHASE_HEAD:
            lizard_head_facing = 1;
            if (escape_frame >= ESCAPE_HEAD_TURN) { escape_phase = ESCAPE_PHASE_BODY; escape_frame = 0; }
            break;
        case ESCAPE_PHASE_BODY:
            lizard_body_facing = 1;
            if (escape_frame >= ESCAPE_BODY_TURN) {
                if (escape_lizard_y_start < GROUND_Y - 15) { escape_phase = ESCAPE_PHASE_FALL; escape_frame = 0; }
                else { escape_phase = ESCAPE_PHASE_RUN; escape_frame = 0; }
            }
            break;
        case ESCAPE_PHASE_FALL:
            if (escape_frame > ESCAPE_FALL_FRAMES) {
                lizard.y = GROUND_Y - 8;
                escape_phase = ESCAPE_PHASE_RUN; escape_frame = 0;
            } else {
                float progress = (float)escape_frame / ESCAPE_FALL_FRAMES;
                lizard.y = escape_lizard_y_start + (GROUND_Y - 8 - escape_lizard_y_start) * progress;
            }
            break;
        case ESCAPE_PHASE_RUN:
            lizard.x += ESCAPE_RUN_SPEED;
            if (lizard.x > 250) return 1;
            break;
    }
    return 0;
}

static void Game3_Update(void) {
    if (restart_hold > 0) restart_hold--;
    if (slingshot_anim > 0) slingshot_anim--;

    if (game_state == STATE_GAME_OVER) return;

    for (int i = 0; i < 3; i++)
        if (heart_state[i] == 1 && --heart_timer[i] == 0) heart_state[i] = 2;

    if (game_state == STATE_ESCAPE) {
        if (UpdateEscape()) game_state = STATE_GAME_OVER;
        return;
    }

    Joystick_Read(&joystick_cfg, &joystick_data);

    joystick_cfg.adc_config.Channel = ADC_CHANNEL_13;
    HAL_ADC_ConfigChannel(&hadc1, &joystick_cfg.adc_config);
    HAL_ADC_Start(&hadc1);
    HAL_ADC_PollForConversion(&hadc1, HAL_MAX_DELAY);
    pot_value = HAL_ADC_GetValue(&hadc1);
    HAL_ADC_Stop(&hadc1);
    if (pot_value < 800) pot_level = 1;
    else if (pot_value < 1600) pot_level = 2;
    else pot_level = 3;

    UpdateDifficulty();
    UpdateBird();

    if (joystick_data.direction == W || joystick_data.direction == E) {
        pos_repeat_cnt++;
        if (pos_repeat_cnt >= POS_REPEAT_DELAY) {
            pos_repeat_cnt = 0;
            if (joystick_data.direction == W) slingshot_x -= POS_STEP;
            else if (joystick_data.direction == E) slingshot_x += POS_STEP;
        }
    } else pos_repeat_cnt = POS_REPEAT_DELAY;
    if (slingshot_x < LEFT_MIN) slingshot_x = LEFT_MIN;
    if (slingshot_x > LEFT_MAX) slingshot_x = LEFT_MAX;

    if (joystick_data.direction == N || joystick_data.direction == S) {
        angle_repeat_cnt++;
        if (angle_repeat_cnt >= ANGLE_REPEAT_DELAY) {
            angle_repeat_cnt = 0;
            if (joystick_data.direction == N) slingshot_angle += ANGLE_STEP;
            else if (joystick_data.direction == S) slingshot_angle -= ANGLE_STEP;
        }
    } else angle_repeat_cnt = ANGLE_REPEAT_DELAY;
    if (slingshot_angle < ANGLE_MIN) slingshot_angle = ANGLE_MIN;
    if (slingshot_angle > ANGLE_MAX) slingshot_angle = ANGLE_MAX;

    if (current_input.btn4_pressed) selected_bug_type = BUG_BEETLE;
    else if (current_input.btn5_pressed) selected_bug_type = BUG_WORM;
    else if (current_input.btn6_pressed) selected_bug_type = BUG_MOTH;

    if (current_input.btn2_pressed) LaunchBug();

    if (bug.active) {
        bug.vy += GRAVITY;
        bug.x += bug.vx;
        bug.y += bug.vy;

        if (difficulty >= 3) {
            float dbx = bug.x - BIRD_X, dby = bug.y - bird_y;
            if (sqrtf(dbx*dbx + dby*dby) < BIRD_HIT_RADIUS) {
                bug.active = 0;
                misses++;
                BreakHeart();
                buzzer_tone(&buzzer_cfg, 250, 100); HAL_Delay(50); buzzer_off(&buzzer_cfg);
                if (misses >= MAX_MISSES) StartEscape();
                return;
            }
        }

        uint8_t out = 0;
        if (bug.x > 240 || bug.x < 0 || bug.y > 240) out = 1;
        if (bug.y >= GROUND_Y) out = 1;
        if (out) {
            bug.active = 0;
            misses++;
            BreakHeart();
            buzzer_tone(&buzzer_cfg, 300, 30); HAL_Delay(50); buzzer_off(&buzzer_cfg);
            if (misses >= MAX_MISSES) StartEscape();
        }

        if (bug.active) {
            float dx = bug.x - lizard.x, dy = bug.y - lizard.y;
            if (sqrtf(dx*dx + dy*dy) < HIT_RADIUS) {
                if (bug.type == lizard.wanted_type) {
                    success++;
                    bug.active = 0;
                    UpdateDifficulty();
                    SpawnLizard();
                    score += difficulty * diff_defs[selected_diff].score_mult;
                    PlayWinSound();
                    PWM_SetDuty(&pwm_cfg, 80); HAL_Delay(50); PWM_SetDuty(&pwm_cfg, 30);
                } else {
                    bug.active = 0;
                    misses++;
                    BreakHeart();
                    buzzer_tone(&buzzer_cfg, 300, 30); HAL_Delay(50); buzzer_off(&buzzer_cfg);
                    if (misses >= MAX_MISSES) StartEscape();
                }
            }
        }
    }
}

static void Game3_Render(void) {
    LCD_Fill_Buffer(0);
    if (game_state == STATE_GAME_OVER) {
        LCD_printString("GAME OVER", 40, 80, 2, 3);
        char score_buf[32]; sprintf(score_buf, "Score: %d", score);
        LCD_printString(score_buf, 60, 140, 2, 2);
        LCD_printString("SW1: Restart", 50, 190, 1, 1);
        LCD_printString("BTN3: Menu", 50, 210, 1, 1);
    } else {
        DrawGroundLeft();
        DrawGroundRight();
        DrawSlingshot((uint16_t)slingshot_x, GROUND_Y, slingshot_angle, slingshot_anim);

        if (difficulty >= 3) DrawBird(BIRD_X, (uint16_t)bird_y);
        if (bug.active) DrawBug((uint16_t)bug.x, (uint16_t)bug.y, bug.type);

        if (game_state != STATE_ESCAPE || escape_phase < ESCAPE_PHASE_FALL)
            if (lizard.y < GROUND_Y - 15) DrawPlatform((uint16_t)lizard.x, (uint16_t)(lizard.y + 10));

        DrawLizard((uint16_t)lizard.x, (uint16_t)lizard.y, 3,
                   lizard_head_facing, lizard_body_facing);

        if (game_state == STATE_PLAYING) {
            const char* want_str = bug_type_names[lizard.wanted_type];
            uint16_t want_x = (lizard.x > 200) ? (lizard.x - 40) : (lizard.x - 20);
            LCD_printString(want_str, want_x, (uint16_t)lizard.y - 28, 1, 1);
        }

        LCD_printString(bug_type_names[selected_bug_type], 5, 5, 1, 1);
        char buf[32];
        sprintf(buf, "Lv:%d Suc:%d", difficulty, success);
        LCD_printString(buf, 5, 20, 1, 1);
        LCD_printString(force_names[pot_level - 1], 5, 35, 1, 1);

        sprintf(buf, "Score:%d", score);
        LCD_printString(buf, 180, 5, 1, 1);
        for (int i = 0; i < 3; i++)
            DrawHeart(180 + i * 14, 22, heart_state[i]);

        if (game_state == STATE_PLAYING) {
            LCD_printString("Joystick: Move/Aim", 5, 215, 1, 1);
            LCD_printString("SW1:Fire SW2/3/4:Bug", 5, 230, 1, 1);
        } else if (game_state == STATE_ESCAPE) {
            LCD_printString("Lizard is escaping...", 40, 215, 1, 1);
        }
    }
    LCD_Refresh(&cfg0);
}

MenuState Game3_Run(void) {
    selected_diff = RunDiffSelect();

    Game3_Reset();
    buzzer_tone(&buzzer_cfg, 1000, 40); HAL_Delay(100); buzzer_off(&buzzer_cfg);

    MenuState next_state = MENU_STATE_HOME;
    while (1) {
        uint32_t frame_start = HAL_GetTick();
        Input_Read();

        if (current_input.btn3_pressed) {
            buzzer_tone(&buzzer_cfg, 600, 30); HAL_Delay(50); buzzer_off(&buzzer_cfg);
            PWM_SetDuty(&pwm_cfg, 50);
            break;
        }

        if (game_state == STATE_GAME_OVER && current_input.btn2_pressed) {
            Game3_Reset();
            continue;
        }

        Game3_Update();
        Game3_Render();

        uint32_t elapsed = HAL_GetTick() - frame_start;
        if (elapsed < FRAME_TIME_MS) HAL_Delay(FRAME_TIME_MS - elapsed);
    }
    return next_state;
}