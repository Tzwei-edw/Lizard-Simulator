#include "collision.h"
#include <math.h>

/*
 * Axis-aligned rectangle collision test.
 * Returns true only when two rectangles overlap by a positive area.
 * Touching edges are treated as non-collision, which avoids sticky edges.
 */
bool Rect_Collide(const Rect_t* a, const Rect_t* b) {
    if (a == 0 || b == 0) return false;

    return !((int32_t)a->x + (int32_t)a->w <= b->x ||
             (int32_t)b->x + (int32_t)b->w <= a->x ||
             (int32_t)a->y + (int32_t)a->h <= b->y ||
             (int32_t)b->y + (int32_t)b->h <= a->y);
}

/*
 * Point-in-rectangle helper used for coins, bushes, and trigger regions.
 * The right and bottom edges are exclusive to keep the test consistent
 * with the rectangle collision function.
 */
bool Point_In_Rect(int16_t px, int16_t py, const Rect_t* rect) {
    if (rect == 0) return false;
    return (px >= rect->x) && (px < rect->x + (int16_t)rect->w) &&
           (py >= rect->y) && (py < rect->y + (int16_t)rect->h);
}

/* Normalize any signed angle into the range [0, 359]. */
static int16_t normalize_angle_deg(int16_t angle) {
    while (angle < 0) angle += 360;
    while (angle >= 360) angle -= 360;
    return angle;
}

/*
 * Sector test used by the falcon field of view.
 * The point must first be inside the circular radius, and then its polar
 * angle must fall within the current viewing direction plus/minus half_angle.
 */
bool Point_In_Sector(int16_t px, int16_t py, int16_t cx, int16_t cy,
                     uint16_t radius, int16_t angle_deg, uint16_t half_angle_deg) {
    int32_t dx = (int32_t)px - cx;
    int32_t dy = (int32_t)py - cy;
    int32_t dist_sq = dx * dx + dy * dy;
    int32_t radius_sq = (int32_t)radius * (int32_t)radius;

    if (dist_sq > radius_sq) {
        return false;
    }

    /* Angle convention: 0 deg = north, 90 deg = east, 180 deg = south, 270 deg = west. */
    float raw = atan2f((float)dx, (float)-dy) * 57.2957795f;
    int16_t point_angle = normalize_angle_deg((int16_t)raw);
    int16_t center_angle = normalize_angle_deg(angle_deg);
    int16_t diff = point_angle - center_angle;

    while (diff > 180) diff -= 360;
    while (diff < -180) diff += 360;

    return (diff >= -(int16_t)half_angle_deg) && (diff <= (int16_t)half_angle_deg);
}
