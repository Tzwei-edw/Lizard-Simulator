#ifndef CAMERA_H
#define CAMERA_H

#include <stdint.h>
#include <stdbool.h>

/*
 * Camera viewport state in world coordinates.
 * x and y store the world position of the top-left corner of the LCD view.
 */
typedef struct {
    int16_t x;
    int16_t y;
    uint16_t width;
    uint16_t height;
    bool minimap_on;
} Camera_t;

/* Single global camera used by Game 1 rendering. */
extern Camera_t g_camera;

/* Initialize the camera viewport size and reset it to the map origin. */
void Camera_Init(uint16_t view_width, uint16_t view_height);
/* Follow a target point, normally the lizard centre, while clamping to map bounds. */
void Camera_Follow(int16_t target_x, int16_t target_y, int16_t map_width, int16_t map_height);
/* Convert a world coordinate into LCD screen coordinates by subtracting camera offset. */
void Camera_WorldToScreen(int16_t world_x, int16_t world_y, int16_t *screen_x, int16_t *screen_y);
/* Coarse culling test: true if a world-space rectangle intersects the viewport. */
bool Camera_IsRectVisible(int16_t world_x, int16_t world_y, uint16_t w, uint16_t h);
void Camera_ToggleMinimap(void);
bool Camera_IsMinimapOn(void);

#endif /* CAMERA_H */
