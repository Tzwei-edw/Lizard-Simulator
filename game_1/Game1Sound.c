#include "Game1Sound.h"

#include "Buzzer.h"
#include "PotVolume.h"
#include "stm32l4xx_hal.h"

#include <stddef.h>

extern Buzzer_cfg_t buzzer_cfg;

/*
 * Runtime state for the currently playing sound sequence.
 * The sound system is non-blocking: it remembers the current step and advances
 * to the next note when HAL_GetTick() reaches next_tick.
 */
typedef struct {
    const Game1SoundStep *steps;
    uint8_t length;
    uint8_t index;
    uint32_t next_tick;
    bool active;
} Game1SoundState;

static Game1SoundState g_sound = {0};
static uint8_t g_master_volume = 100U;
static uint32_t g_last_pot_tick = 0U;

/*
 * Sound editing guide:
 * 1) Each row is {frequency in Hz, duration in ms, volume in percent}.
 * 2) freq_hz = 0 means a pause/silence step.
 * 3) Higher frequency gives a sharper sound; lower frequency gives a deeper sound.
 * 4) Larger volume is louder; smaller duration_ms makes the note shorter.
 */
static const Game1SoundStep g_intro_seq[] = {
    {NOTE_C5, 140, 34},
    {NOTE_E5, 140, 34},
    {NOTE_G5, 180, 36},
    {0,       70,   0},
    {NOTE_E5, 120, 30},
    {NOTE_G5, 160, 34},
    {NOTE_C6, 240, 38}
};

static const Game1SoundStep g_coin_seq[] = {
    {NOTE_G6, 55, 32},
    {NOTE_C7, 70, 36}
};

static const Game1SoundStep g_win_seq[] = {
    {NOTE_C5, 110, 34},
    {NOTE_E5, 110, 34},
    {NOTE_G5, 140, 36},
    {NOTE_C6, 260, 40}
};

static const Game1SoundStep g_lose_seq[] = {
    {NOTE_G4, 140, 34},
    {NOTE_E4, 160, 32},
    {NOTE_C4, 260, 30}
};

/* Scale the per-note volume by the potentiometer-controlled master volume. */
static uint8_t Game1Sound_ApplyMasterVolume(uint8_t step_volume) {
    uint32_t scaled = ((uint32_t)step_volume * g_master_volume) / 100U;
    if (scaled > 100U) {
        scaled = 100U;
    }
    return (uint8_t)scaled;
}

/* Start one note or silence step on the buzzer. */
static void Game1Sound_ApplyStep(const Game1SoundStep *step) {
    uint8_t actual_volume;

    if (step == NULL || step->freq_hz == 0 || step->volume == 0) {
        buzzer_off(&buzzer_cfg);
    } else {
        actual_volume = Game1Sound_ApplyMasterVolume(step->volume);
        buzzer_tone(&buzzer_cfg, step->freq_hz, actual_volume);
    }
}

/* Begin a complete sound sequence from its first step. */
static void Game1Sound_StartSequence(const Game1SoundStep *steps, uint8_t length) {
    if (steps == NULL || length == 0) {
        Game1Sound_Stop();
        return;
    }

    g_sound.steps = steps;
    g_sound.length = length;
    g_sound.index = 0;
    g_sound.active = true;
    g_sound.next_tick = HAL_GetTick() + steps[0].duration_ms;
    Game1Sound_ApplyStep(&steps[0]);
}

void Game1Sound_Init(void) {
    PotVolume_Init();
    g_master_volume = PotVolume_ReadPercentFiltered();
    g_last_pot_tick = HAL_GetTick();
    g_sound.steps = NULL;
    g_sound.length = 0;
    g_sound.index = 0;
    g_sound.next_tick = 0;
    g_sound.active = false;
    buzzer_off(&buzzer_cfg);
}

/*
 * Update must be called frequently from the game loop.
 * It reads the potentiometer periodically and advances the active sound
 * sequence without blocking the LCD, joystick, or game logic.
 */
void Game1Sound_Update(void) {
    uint32_t now = HAL_GetTick();

    if ((uint32_t)(now - g_last_pot_tick) >= 50U) {
        g_last_pot_tick = now;
        Game1Sound_SetMasterVolume(PotVolume_ReadPercentFiltered());
    }

    if (!g_sound.active) {
        return;
    }
    if ((int32_t)(now - g_sound.next_tick) < 0) {
        return;
    }

    g_sound.index++;
    if (g_sound.index >= g_sound.length) {
        Game1Sound_Stop();
        return;
    }

    Game1Sound_ApplyStep(&g_sound.steps[g_sound.index]);
    g_sound.next_tick = now + g_sound.steps[g_sound.index].duration_ms;
}

void Game1Sound_Stop(void) {
    g_sound.steps = NULL;
    g_sound.length = 0;
    g_sound.index = 0;
    g_sound.next_tick = 0;
    g_sound.active = false;
    buzzer_off(&buzzer_cfg);
}

void Game1Sound_PlayIntro(void) {
    Game1Sound_StartSequence(g_intro_seq, (uint8_t)(sizeof(g_intro_seq) / sizeof(g_intro_seq[0])));
}

void Game1Sound_PlayCoin(void) {
    Game1Sound_StartSequence(g_coin_seq, (uint8_t)(sizeof(g_coin_seq) / sizeof(g_coin_seq[0])));
}

void Game1Sound_PlayWin(void) {
    Game1Sound_StartSequence(g_win_seq, (uint8_t)(sizeof(g_win_seq) / sizeof(g_win_seq[0])));
}

void Game1Sound_PlayLose(void) {
    Game1Sound_StartSequence(g_lose_seq, (uint8_t)(sizeof(g_lose_seq) / sizeof(g_lose_seq[0])));
}

void Game1Sound_SetMasterVolume(uint8_t volume_percent) {
    if (volume_percent > 100U) {
        volume_percent = 100U;
    }
    g_master_volume = volume_percent;
}

uint8_t Game1Sound_GetMasterVolume(void) {
    return g_master_volume;
}
