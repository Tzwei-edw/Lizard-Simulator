#include "PotVolume.h"

#include "adc.h"
#include "main.h"
#include "stm32l4xx_hal.h"

extern ADC_HandleTypeDef hadc1;

static ADC_ChannelConfTypeDef s_pot_cfg;
static uint8_t s_last_percent = 70U;

/*
 * PC4 is used as the analog master-volume input.
 * The pin is configured here so the feature remains local to Game 1.
 */
void PotVolume_Init(void)
{
    __HAL_RCC_GPIOC_CLK_ENABLE();

    GPIO_InitTypeDef GPIO_InitStruct = {0};
    GPIO_InitStruct.Pin = POT_VOL_Pin;
    GPIO_InitStruct.Mode = GPIO_MODE_ANALOG_ADC_CONTROL;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(POT_VOL_GPIO_Port, &GPIO_InitStruct);

    s_pot_cfg.Channel = ADC_CHANNEL_13; /* PC4 */
    s_pot_cfg.Rank = ADC_REGULAR_RANK_1;
    s_pot_cfg.SamplingTime = ADC_SAMPLETIME_47CYCLES_5;
    s_pot_cfg.SingleDiff = ADC_SINGLE_ENDED;
    s_pot_cfg.OffsetNumber = ADC_OFFSET_NONE;
    s_pot_cfg.Offset = 0;
}

/*
 * Read one raw ADC sample from the potentiometer.
 * The ADC channel is configured on demand because the same ADC peripheral is
 * also shared with the joystick library.
 */
uint16_t PotVolume_ReadRaw(void)
{
    uint16_t raw = 0U;

    HAL_ADC_Stop(&hadc1);

    if (HAL_ADC_ConfigChannel(&hadc1, &s_pot_cfg) != HAL_OK) {
        return 0U;
    }

    if (HAL_ADC_Start(&hadc1) != HAL_OK) {
        return 0U;
    }

    if (HAL_ADC_PollForConversion(&hadc1, 10U) == HAL_OK) {
        raw = (uint16_t)HAL_ADC_GetValue(&hadc1);
    }

    HAL_ADC_Stop(&hadc1);
    return raw;
}

/* Convert the 12-bit ADC reading into a 0-100 percent volume value. */
uint8_t PotVolume_ReadPercent(void)
{
    uint16_t raw = PotVolume_ReadRaw();
    uint32_t pct = ((uint32_t)raw * 100U) / 4095U;

    if (pct < 3U) {
        pct = 0U;
    }
    if (pct > 100U) {
        pct = 100U;
    }

    return (uint8_t)pct;
}

/*
 * Apply a simple low-pass filter so small ADC noise does not make the buzzer
 * volume jump abruptly while the potentiometer is being adjusted.
 */
uint8_t PotVolume_ReadPercentFiltered(void)
{
    uint8_t now = PotVolume_ReadPercent();
    s_last_percent = (uint8_t)((3U * s_last_percent + now) / 4U);
    return s_last_percent;
}
