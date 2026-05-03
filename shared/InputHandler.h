#ifndef INPUT_HANDLER_H
#define INPUT_HANDLER_H

#include <stdint.h>

typedef struct {
    uint8_t btn2_pressed;   // SW1 (PC2) 投掷虫子
    uint8_t btn3_pressed;   // 摇杆按键 退出
    uint8_t btn4_pressed;   // SW2 (PA8) 选择甲虫
    uint8_t btn5_pressed;   // SW3 (PA10) 选择蠕虫
    uint8_t btn6_pressed;   // SW4 (PA7) 选择飞蛾
} InputState;

extern InputState current_input;

void Input_Init(void);
void Input_Read(void);

#endif
