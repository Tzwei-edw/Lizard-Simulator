#ifndef TIMER_UTILS_H
#define TIMER_UTILS_H

#include <stdint.h>
#include <stdbool.h>

uint32_t Timer_GetTick(void);
bool Timer_IsTimeout(uint32_t start_tick, uint32_t timeout_ms);
void Timer_Delay(uint32_t delay_ms);

#endif
