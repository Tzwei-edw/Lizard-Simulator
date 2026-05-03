#include "SevenSeg.h"

#include "main.h"
#include "stm32l4xx_hal.h"

typedef struct {
    GPIO_TypeDef *port;
    uint16_t pin;
} SegmentPin_t;

enum { SEG_A = 0, SEG_B, SEG_C, SEG_D, SEG_E, SEG_F, SEG_G };

/* Standard seven-segment masks in bit order A B C D E F G.
 * Hardware is HDSP-5503 common-cathode, so GPIO HIGH lights a segment. */
static const uint8_t g_digit_masks[10] = {
    0x3F, 0x06, 0x5B, 0x4F, 0x66,
    0x6D, 0x7D, 0x07, 0x7F, 0x6F
};

/*
 * Mapping from logical segment names to GPIO pins for the tens digit.
 * The real hardware wiring has already been accounted for here, so higher
 * level code can simply request a number without knowing the pin layout.
 */
static const SegmentPin_t g_tens_pins[7] = {
    {TENS_A_GPIO_Port, TENS_A_Pin}, {TENS_B_GPIO_Port, TENS_B_Pin},
    {TENS_C_GPIO_Port, TENS_C_Pin}, {TENS_D_GPIO_Port, TENS_D_Pin},
    {TENS_E_GPIO_Port, TENS_E_Pin}, {TENS_F_GPIO_Port, TENS_F_Pin},
    {TENS_G_GPIO_Port, TENS_G_Pin}
};

/*
 * Mapping for the ones digit. The array order still follows A B C D E F G,
 * even if the physical jumper wires had to be rearranged during debugging.
 */
static const SegmentPin_t g_ones_pins[7] = {
    {ONES_A_GPIO_Port, ONES_A_Pin}, {ONES_B_GPIO_Port, ONES_B_Pin},
    {ONES_E_GPIO_Port, ONES_E_Pin}, {ONES_D_GPIO_Port, ONES_D_Pin},
    {ONES_F_GPIO_Port, ONES_F_Pin}, {ONES_C_GPIO_Port, ONES_C_Pin},
    {ONES_G_GPIO_Port, ONES_G_Pin}
};

static bool g_leading_zero = true;

/*
 * Reconfigure all seven-segment pins as push-pull GPIO outputs.
 * This protects the display from earlier CubeMX alternate-function settings.
 */
static void SevenSeg_ConfigPin(GPIO_TypeDef *port, uint16_t pin)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    HAL_GPIO_DeInit(port, pin);

    GPIO_InitStruct.Pin = pin;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;

    HAL_GPIO_Init(port, &GPIO_InitStruct);
    HAL_GPIO_WritePin(port, pin, GPIO_PIN_RESET);
}

static void SevenSeg_ReconfigurePinsAsGPIO(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE();

    for (int i = 0; i < 7; ++i) {
        SevenSeg_ConfigPin(g_tens_pins[i].port, g_tens_pins[i].pin);
        SevenSeg_ConfigPin(g_ones_pins[i].port, g_ones_pins[i].pin);
    }
}

/* Write one decimal digit by enabling the corresponding A-G segments. */
static void WriteDigit(const SegmentPin_t *pins, uint8_t value, bool blank) {
    uint8_t mask = 0;
    if (!blank && value <= 9U) {
        mask = g_digit_masks[value];
    }
    for (int i = 0; i < 7; ++i) {
        GPIO_PinState state = ((mask >> i) & 0x1U) ? GPIO_PIN_SET : GPIO_PIN_RESET;
        HAL_GPIO_WritePin(pins[i].port, pins[i].pin, state);
    }
}

void SevenSeg_Init(void) {
    SevenSeg_ReconfigurePinsAsGPIO();
    SevenSeg_Blank();
}

void SevenSeg_Blank(void) {
    WriteDigit(g_tens_pins, 0U, true);
    WriteDigit(g_ones_pins, 0U, true);
}

void SevenSeg_SetLeadingZero(bool enabled) {
    g_leading_zero = enabled;
}

/* Display a two-digit countdown value in the range 0-99. */
void SevenSeg_SetNumber(uint8_t value) {
    uint8_t tens;
    uint8_t ones;
    bool blank_tens;

    if (value > 99U) value = 99U;

    tens = (uint8_t)(value / 10U);
    ones = (uint8_t)(value % 10U);
    blank_tens = (!g_leading_zero && value < 10U);

    WriteDigit(g_tens_pins, tens, blank_tens);
    WriteDigit(g_ones_pins, ones, false);
}
