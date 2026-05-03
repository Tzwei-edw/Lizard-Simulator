#include "Game_1.h"

#include "game1_port.h"
#include "camera.h"
#include "lizard_game.h"
#include "timer_utils.h"
#include "SevenSeg.h"
#include "Game1Sound.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

/*
 * Game 1 uses a small state machine:
 * STORY shows the introduction, RUNNING updates the actual game, and
 * RESULT_WAIT keeps the win/death screen visible until BT3 returns to menu.
 */
typedef enum {
    GAME1_STORY = 0,
    GAME1_RUNNING,
    GAME1_RESULT_WAIT
} Game1State;

#define FRAME_INTERVAL_MS 50U

static Game1State g_game_state = GAME1_STORY;
static int g_final_score = 0;
static bool g_final_win = false;
static LizardDeathReason g_final_death_reason = LIZARD_DEATH_NONE;

/* Draw the introduction screen and start the opening sound effect. */
static void ShowStoryScreen(void) {
    LCD_Fill_Buffer(0);
    LCD_printString("THE LAST CRAWL", 26, 18, 1, 2);
    LCD_printString("A tiny lizard is", 20, 58, 1, 2);
    LCD_printString("lost in the wild.", 20, 82, 1, 2);
    LCD_printString("Use joystick to crawl", 12, 116, 1, 1);
    LCD_printString("home before time runs", 12, 132, 1, 1);
    LCD_printString("out. Collect coins,", 12, 148, 1, 1);
    LCD_printString("avoid traps, streams", 12, 164, 1, 1);
    LCD_printString("and the falcon scout.", 12, 180, 1, 1);
    LCD_printString("BT2: minimap", 12, 206, 1, 1);
    LCD_printString("BT3: start", 12, 220, 5, 1);
    LCD_Refresh(&cfg0);
    Game1Sound_PlayIntro();
}

/* Draw the final result screen and explain the death reason when needed. */
static void ShowResultScreen(bool is_win, int score, LizardDeathReason death_reason) {
    char buf[32];

    LCD_Fill_Buffer(0);
    if (is_win) {
        LCD_printString("YOU WIN!", 64, 56, 3, 3);
        LCD_printString("The lizard made it", 28, 104, 1, 1);
        Game1Sound_PlayWin();
    } else {
        const char *line1 = "The journey failed.";
        const char *line2 = "";

        LCD_printString("GAME OVER", 46, 44, 2, 3);

        switch (death_reason) {
            case LIZARD_DEATH_TIMEOUT:
                line1 = "Time ran out";
                line2 = "before reaching home.";
                break;
            case LIZARD_DEATH_STREAM:
                line1 = "Fell into";
                line2 = "the stream.";
                break;
            case LIZARD_DEATH_TRAP:
                line1 = "Stepped on";
                line2 = "a trap.";
                break;
            case LIZARD_DEATH_FALCON:
                line1 = "Spotted by";
                line2 = "the falcon scout.";
                break;
            case LIZARD_DEATH_NONE:
            default:
                break;
        }

        LCD_printString(line1, 28, 98, 1, 2);
        if (line2[0] != '\0') {
            LCD_printString(line2, 28, 118, 1, 2);
        }
        Game1Sound_PlayLose();
    }

    snprintf(buf, sizeof(buf), "Score: %d", score);
    LCD_printString(buf, 62, 146, 1, 2);
    LCD_printString("Press BT3 to menu", 42, 200, 1, 1);
    LCD_Refresh(&cfg0);
}

/*
 * Convert the joystick library's 8-way direction enum into a simple movement
 * vector used by the lizard game logic.
 */
static void ReadJoystickDirection(int8_t *move_x, int8_t *move_y, bool *moving) {
    UserInput input;

    *move_x = 0;
    *move_y = 0;
    *moving = false;

    Joystick_Read(&joystick_cfg, &joystick_data);
    input = Joystick_GetInput(&joystick_data);

    switch (input.direction) {
        case N:  *move_y = -1; break;
        case NE: *move_x =  1; *move_y = -1; break;
        case E:  *move_x =  1; break;
        case SE: *move_x =  1; *move_y =  1; break;
        case S:  *move_y =  1; break;
        case SW: *move_x = -1; *move_y =  1; break;
        case W:  *move_x = -1; break;
        case NW: *move_x = -1; *move_y = -1; break;
        case CENTRE:
        default:
            break;
    }

    *moving = (*move_x != 0 || *move_y != 0);
}

/*
 * Main entry point called by the menu.
 * It owns the Game 1 loop and returns to the menu when the player presses BT3
 * on the result screen.
 */
MenuState Game1_Run(void) {
    uint32_t last_frame_tick = 0;
    MenuState exit_state = MENU_STATE_HOME;

    g_game_state = GAME1_STORY;
    g_final_score = 0;
    g_final_win = false;
    g_final_death_reason = LIZARD_DEATH_NONE;

    SevenSeg_Init();
    SevenSeg_SetLeadingZero(false);
    SevenSeg_Blank();
    Game1Sound_Init();
    ShowStoryScreen();

    while (1) {
        uint32_t now = Timer_GetTick();
        Input_Read();

        if (g_game_state == GAME1_STORY) {
            if (current_input.btn3_pressed) {
                Game1Sound_Stop();
                Camera_Init(240, 240);
                LizardGame_Init();
                SevenSeg_SetNumber(LizardGame_GetRemainingSeconds());
                g_game_state = GAME1_RUNNING;
                last_frame_tick = now;
            }
        }
        else if (g_game_state == GAME1_RESULT_WAIT) {
            if (current_input.btn3_pressed) {
                break;
            }
        }

        if (g_game_state == GAME1_RUNNING && current_input.btn2_pressed) {
            Camera_ToggleMinimap();
        }

        if (g_game_state == GAME1_RUNNING && (now - last_frame_tick >= FRAME_INTERVAL_MS)) {
            int8_t move_x = 0;
            int8_t move_y = 0;
            bool moving = false;

            last_frame_tick = now;
            ReadJoystickDirection(&move_x, &move_y, &moving);
            LizardGame_Update(move_x, move_y, moving);
            SevenSeg_SetNumber(LizardGame_GetRemainingSeconds());

            if (LizardGame_IsGameOver()) {
                g_final_score = LizardGame_GetScore();
                g_final_win = false;
                g_final_death_reason = LizardGame_GetDeathReason();
                SevenSeg_Blank();
                ShowResultScreen(false, g_final_score, g_final_death_reason);
                g_game_state = GAME1_RESULT_WAIT;
            }
            else if (LizardGame_IsWin()) {
                g_final_score = LizardGame_GetScore();
                g_final_win = true;
                g_final_death_reason = LIZARD_DEATH_NONE;
                SevenSeg_Blank();
                ShowResultScreen(true, g_final_score, g_final_death_reason);
                g_game_state = GAME1_RESULT_WAIT;
            }
            else {
                (void)g_final_win;
                LizardGame_Draw();
                if (Camera_IsMinimapOn()) {
                    LizardGame_DrawMinimap();
                }
                LCD_Refresh(&cfg0);
            }
        }

        Game1Sound_Update();
        HAL_Delay(1);
    }

    Game1Sound_Stop();
    SevenSeg_Blank();
    return exit_state;
}
