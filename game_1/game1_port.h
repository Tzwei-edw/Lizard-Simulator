#ifndef GAME1_PORT_H
#define GAME1_PORT_H

/*
 * This header isolates Game 1 from the project template's external interfaces.
 * If the joystick header name or global variable names are different in
 * another template, this is the only adapter file that should need changing.
 */

#include "LCD.h"
#include "InputHandler.h"
#include "Menu.h"
#include "stm32l4xx_hal.h"

/* Global LCD configuration, normally defined by the project template. */
extern ST7789V2_cfg_t cfg0;

/*
 * Joystick adapter:
 * 1) If the joystick library header is not "Joystick.h", change the include below.
 * 2) If the global joystick instance names are different, change the extern declarations below.
 */
#include "Joystick.h"
extern Joystick_cfg_t joystick_cfg;
extern Joystick_t     joystick_data;

/*
 * Optional sound hooks.
 * The default implementation does nothing, so the game can still compile even
 * before a buzzer API has been connected. If a different sound system is used,
 * define these macros before including this header.
 */
#ifndef GAME1_SOUND_START
#define GAME1_SOUND_START()        ((void)0)
#endif

#ifndef GAME1_SOUND_COIN
#define GAME1_SOUND_COIN()         ((void)0)
#endif

#ifndef GAME1_SOUND_DANGER
#define GAME1_SOUND_DANGER()       ((void)0)
#endif

#ifndef GAME1_SOUND_WIN
#define GAME1_SOUND_WIN()          ((void)0)
#endif

#ifndef GAME1_SOUND_LOSE
#define GAME1_SOUND_LOSE()         ((void)0)
#endif

#ifndef GAME1_SOUND_UPDATE
#define GAME1_SOUND_UPDATE()       ((void)0)
#endif

#endif /* GAME1_PORT_H */
