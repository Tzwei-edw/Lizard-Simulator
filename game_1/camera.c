#include "camera.h"

Camera_t g_camera;

/* Clamp helper used to prevent the camera from moving outside the world map. */
static int16_t clamp_i16(int32_t value, int16_t min_v, int16_t max_v) {
    if (value < min_v) return min_v;
    if (value > max_v) return max_v;
    return (int16_t)value;
}

/* Reset the camera to the origin and store the LCD viewport size. */
void Camera_Init(uint16_t view_width, uint16_t view_height) {
    g_camera.x = 0;
    g_camera.y = 0;
    g_camera.width = view_width;
    g_camera.height = view_height;
    g_camera.minimap_on = false;
}

/*
 * Keep the target near the centre of the display.
 * The desired camera position is then clamped so no blank area outside the map
 * is shown when the lizard approaches an edge.
 */
void Camera_Follow(int16_t target_x, int16_t target_y, int16_t map_width, int16_t map_height) {
    int32_t desired_x = (int32_t)target_x - (int32_t)g_camera.width / 2;
    int32_t desired_y = (int32_t)target_y - (int32_t)g_camera.height / 2;

    int16_t max_x = (map_width  > (int16_t)g_camera.width)  ? (map_width  - (int16_t)g_camera.width)  : 0;
    int16_t max_y = (map_height > (int16_t)g_camera.height) ? (map_height - (int16_t)g_camera.height) : 0;

    g_camera.x = clamp_i16(desired_x, 0, max_x);
    g_camera.y = clamp_i16(desired_y, 0, max_y);
}

/*
 * Convert world coordinates to screen coordinates.
 * The returned values can be negative for partially visible objects, so callers
 * that draw shapes must clip before passing coordinates to LCD functions.
 */
void Camera_WorldToScreen(int16_t world_x, int16_t world_y, int16_t *screen_x, int16_t *screen_y) {
    if (screen_x != 0) {
        *screen_x = world_x - g_camera.x;
    }
    if (screen_y != 0) {
        *screen_y = world_y - g_camera.y;
    }
}

/*
 * Test whether a rectangle intersects the current viewport.
 * This is used as a fast coarse culling step before the more detailed
 * screen-space clipping performed in lizard_game.c.
 */
bool Camera_IsRectVisible(int16_t world_x, int16_t world_y, uint16_t w, uint16_t h) {
    int32_t obj_left   = world_x;
    int32_t obj_top    = world_y;
    int32_t obj_right  = world_x + (int32_t)w - 1;
    int32_t obj_bottom = world_y + (int32_t)h - 1;

    int32_t view_left   = g_camera.x;
    int32_t view_top    = g_camera.y;
    int32_t view_right  = g_camera.x + (int32_t)g_camera.width - 1;
    int32_t view_bottom = g_camera.y + (int32_t)g_camera.height - 1;

    if (obj_right < view_left)   return false;
    if (obj_left > view_right)   return false;
    if (obj_bottom < view_top)   return false;
    if (obj_top > view_bottom)   return false;
    return true;
}

void Camera_ToggleMinimap(void) {
    g_camera.minimap_on = !g_camera.minimap_on;
}

bool Camera_IsMinimapOn(void) {
    return g_camera.minimap_on;
}
