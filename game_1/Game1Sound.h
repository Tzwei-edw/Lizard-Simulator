#ifndef GAME1_SOUND_H
#define GAME1_SOUND_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint16_t freq_hz;     /* 0 = silence/rest */
    uint16_t duration_ms;
    uint8_t volume;       /* 0..100 */
} Game1SoundStep;

void Game1Sound_Init(void);
void Game1Sound_Update(void);
void Game1Sound_Stop(void);
void Game1Sound_SetMasterVolume(uint8_t volume_percent);
uint8_t Game1Sound_GetMasterVolume(void);

void Game1Sound_PlayIntro(void);
void Game1Sound_PlayCoin(void);
void Game1Sound_PlayWin(void);
void Game1Sound_PlayLose(void);

#ifdef __cplusplus
}
#endif

#endif /* GAME1_SOUND_H */
