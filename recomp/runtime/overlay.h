// The settings menu inside the game window (F10, F1 or Esc). It is drawn into a picture of
// its own, which the window's present path copies over the game picture, so it works with
// no help from the game. Changes are saved to the same settings file the launcher uses and
// the running game picks them up at once (window.c).
#pragma once
#include <stdint.h>

#ifdef _WIN32
void overlay_init(void);
int overlay_visible(void);
void overlay_toggle(void);
// Press or repeat of a GLFW key. 1 if the menu used it.
int overlay_key(int key, int action);
// Window pixels. Click and move return 1 while the menu is open.
int overlay_click(double x, double y, int button, int action);
void overlay_move(double x, double y);
// The menu as BGRA pixels for a window of this size, and where it goes; 0 if it is closed
// or the window is too small.
const uint32_t *overlay_image(int window_width, int window_height, int *x, int *y, int *width, int *height);
#else
static inline void overlay_init(void) {}
static inline int overlay_visible(void) { return 0; }
static inline void overlay_toggle(void) {}
static inline int overlay_key(int key, int action) { (void)key; (void)action; return 0; }
static inline int overlay_click(double x, double y, int button, int action) { (void)x; (void)y; (void)button; (void)action; return 0; }
static inline void overlay_move(double x, double y) { (void)x; (void)y; }
static inline const uint32_t *overlay_image(int w, int h, int *x, int *y, int *pw, int *ph) { (void)w; (void)h; (void)x; (void)y; (void)pw; (void)ph; return 0; }
#endif

// Set by the menu when it saved a change, so the window looks at the file now.
void window_settings_changed(void);
// A key from the keyboard, or a gamepad button the window passes on, that opens or closes the menu.
