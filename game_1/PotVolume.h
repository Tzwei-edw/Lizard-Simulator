#ifndef POT_VOLUME_H
#define POT_VOLUME_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void PotVolume_Init(void);
uint16_t PotVolume_ReadRaw(void);
uint8_t PotVolume_ReadPercent(void);
uint8_t PotVolume_ReadPercentFiltered(void);

#ifdef __cplusplus
}
#endif

#endif /* POT_VOLUME_H */
