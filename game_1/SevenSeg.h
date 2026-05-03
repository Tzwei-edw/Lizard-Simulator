#ifndef GAME1_SEVENSEG_H
#define GAME1_SEVENSEG_H

#include <stdbool.h>
#include <stdint.h>

void SevenSeg_Init(void);
void SevenSeg_Blank(void);
void SevenSeg_SetNumber(uint8_t value);
void SevenSeg_SetLeadingZero(bool enabled);

#endif /* GAME1_SEVENSEG_H */
