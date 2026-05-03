#include "InputHandler.h"
#include "main.h"

InputState current_input = {0};

static volatile uint8_t btn2_raw_press = 0;
static volatile uint8_t btn3_raw_press = 0;
static volatile uint8_t btn4_raw_press = 0;
static volatile uint8_t btn5_raw_press = 0;
static volatile uint8_t btn6_raw_press = 0;

void Input_Init(void) {
    current_input.btn2_pressed = 0;
    current_input.btn3_pressed = 0;
    current_input.btn4_pressed = 0;
    current_input.btn5_pressed = 0;
    current_input.btn6_pressed = 0;
    btn2_raw_press = 0;
    btn3_raw_press = 0;
    btn4_raw_press = 0;
    btn5_raw_press = 0;
    btn6_raw_press = 0;
}

void Input_Read(void) {
    current_input.btn2_pressed = btn2_raw_press;
    current_input.btn3_pressed = btn3_raw_press;
    current_input.btn4_pressed = btn4_raw_press;
    current_input.btn5_pressed = btn5_raw_press;
    current_input.btn6_pressed = btn6_raw_press;
    
    btn2_raw_press = 0;
    btn3_raw_press = 0;
    btn4_raw_press = 0;
    btn5_raw_press = 0;
    btn6_raw_press = 0;
}

void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin) {
    static uint32_t last_btn2_time = 0;
    static uint32_t last_btn3_time = 0;
    static uint32_t last_btn4_time = 0;
    static uint32_t last_btn5_time = 0;
    static uint32_t last_btn6_time = 0;
    uint32_t now = HAL_GetTick();
    
    if (GPIO_Pin == BTN2_Pin) {
        if ((now - last_btn2_time) > 200) {
            last_btn2_time = now;
            HAL_GPIO_TogglePin(GPIOA, GPIO_PIN_5);
            btn2_raw_press = 1;
        }
    }
    else if (GPIO_Pin == BTN3_Pin) {
        if ((now - last_btn3_time) > 200) {
            last_btn3_time = now;
            HAL_GPIO_TogglePin(GPIOA, GPIO_PIN_5);
            btn3_raw_press = 1;
        }
    }
    else if (GPIO_Pin == BTN4_Pin) {   // SW2 (PA8)
        if ((now - last_btn4_time) > 200) {
            last_btn4_time = now;
            HAL_GPIO_TogglePin(GPIOA, GPIO_PIN_5);
            btn4_raw_press = 1;
        }
    }
    else if (GPIO_Pin == BTN5_Pin) {   // SW3 (PA10)
        if ((now - last_btn5_time) > 200) {
            last_btn5_time = now;
            HAL_GPIO_TogglePin(GPIOA, GPIO_PIN_5);
            btn5_raw_press = 1;
        }
    }
    else if (GPIO_Pin == BTN6_Pin) {   // SW4 (PA7)
        if ((now - last_btn6_time) > 200) {
            last_btn6_time = now;
            HAL_GPIO_TogglePin(GPIOA, GPIO_PIN_5);
            btn6_raw_press = 1;
        }
    }
}
