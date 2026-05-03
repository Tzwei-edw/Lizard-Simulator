#ifndef LIZARD_GAME_H
#define LIZARD_GAME_H

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    LIZARD_DEATH_NONE = 0,
    LIZARD_DEATH_TIMEOUT,
    LIZARD_DEATH_STREAM,
    LIZARD_DEATH_TRAP,
    LIZARD_DEATH_FALCON
} LizardDeathReason;

void LizardGame_Init(void);
void LizardGame_Update(int8_t move_x, int8_t move_y, bool moving);
void LizardGame_Draw(void);
void LizardGame_DrawMinimap(void);
bool LizardGame_IsGameOver(void);
bool LizardGame_IsWin(void);
int  LizardGame_GetScore(void);
uint8_t LizardGame_GetRemainingSeconds(void);
LizardDeathReason LizardGame_GetDeathReason(void);

#endif /* LIZARD_GAME_H */
