#include "timer_utils.h"
#include "stm32l4xx_hal.h"

uint32_t Timer_GetTick(void) {
    return HAL_GetTick();
}

bool Timer_IsTimeout(uint32_t start_tick, uint32_t timeout_ms) {
    return (HAL_GetTick() - start_tick) >= timeout_ms;
}

void Timer_Delay(uint32_t delay_ms) {
    HAL_Delay(delay_ms);
}
