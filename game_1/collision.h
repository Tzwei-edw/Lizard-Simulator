#ifndef COLLISION_H
#define COLLISION_H

#include <stdint.h>
#include <stdbool.h>

typedef struct {
    int16_t x, y;
    uint16_t w, h;
} Rect_t;

bool Rect_Collide(const Rect_t* a, const Rect_t* b);
bool Point_In_Rect(int16_t px, int16_t py, const Rect_t* rect);
bool Point_In_Sector(int16_t px, int16_t py, int16_t cx, int16_t cy,
                     uint16_t radius, int16_t angle_deg, uint16_t half_angle_deg);

#endif
