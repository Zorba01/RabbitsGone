// The game's window. The Mac needs it created and serviced on the main thread;
// drawing happens on the game's thread.
#ifdef GX_WITH_VULKAN
#include <vulkan/vulkan.h>
#define GLFW_INCLUDE_VULKAN
#else
#define GLFW_INCLUDE_NONE
#endif
#include <GLFW/glfw3.h>
#ifdef __APPLE__
#include <objc/message.h>
#include <objc/runtime.h>
#endif
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio.h"
#include "diag.h"
#include "console.h"
#include "launcher.h"
#include "overlay.h"
#include "controllers.h"
#include "gx_backend.h"
#include "hardware.h"
#include "pads.h"
#include "input.h"
#include "ios.h"

enum { WINDOW_HEIGHT = 720, POWER_OFF_SECONDS = 5 };
#include "version.h"

#ifdef _WIN32
#include <windows.h>
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#define WINDOW_TITLE "Rabbits Gone"
#else
#define WINDOW_TITLE "Wii Recomp"
#endif

// The loading screen, shown until the game presents its first picture: what the console
// is doing now, and a bar. The last stage, the game's own start, is measured against how
// long it took last time (boot-seconds.txt), or a guess the first time.
static GLFWwindow *window;
static char loading_text[96] = "Starting";
static _Atomic int loading_percent, loading_done;
static double loading_since, loading_stage_since, last_boot_seconds;

void window_loading(const char *text, int percent) {
  snprintf(loading_text, sizeof loading_text, "%s", text);
  atomic_store(&loading_percent, percent);
  loading_stage_since = glfwGetTime();
}

#ifdef _WIN32
static void paint_loading(void) {
  HWND handle = glfwGetWin32Window(window);
  RECT rect;
  if (!handle || !GetClientRect(handle, &rect)) return;
  int w = rect.right, h = rect.bottom, percent = atomic_load(&loading_percent);
  if (w < 16 || h < 16) return;
  if (percent >= 40 && percent < 95) {  // The game's own start: follows the clock.
    double expected = last_boot_seconds > 1 ? last_boot_seconds : 40, took = glfwGetTime() - loading_stage_since;
    percent = 40 + (int)(55 * (took / expected > 1 ? 1 : took / expected));
  }
  HDC screen = GetDC(handle), memory = CreateCompatibleDC(screen);
  HBITMAP bitmap = CreateCompatibleBitmap(screen, w, h), old = SelectObject(memory, bitmap);
  HBRUSH back = CreateSolidBrush(RGB(21, 21, 28)), gold = CreateSolidBrush(RGB(232, 181, 58)), panel = CreateSolidBrush(RGB(48, 44, 56));
  FillRect(memory, &rect, back);
  int bar_w = w * 6 / 10, bar_x = (w - bar_w) / 2, bar_y = h * 6 / 10, bar_h = h / 60 > 8 ? h / 60 : 8;
  RECT bar = {bar_x, bar_y, bar_x + bar_w, bar_y + bar_h}, fill = bar;
  FillRect(memory, &bar, panel);
  fill.right = bar_x + bar_w * percent / 100;
  FillRect(memory, &fill, gold);
  SetBkMode(memory, TRANSPARENT);
  HFONT big = CreateFontA(h / 9, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
  HFONT small = CreateFontA(h / 28 > 14 ? h / 28 : 14, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
  HGDIOBJ before = SelectObject(memory, big);
  char line[160];
  RECT title = {0, h * 3 / 10, w, h * 5 / 10};
  SetTextColor(memory, RGB(232, 181, 58));
  DrawTextA(memory, "RABBITS GONE", -1, &title, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
  SelectObject(memory, small);
  SetTextColor(memory, RGB(240, 236, 226));
  snprintf(line, sizeof line, "%s  -  %d%%", loading_text, percent);
  RECT text = {0, bar_y + bar_h + 12, w, bar_y + bar_h + 12 + h / 12};
  DrawTextA(memory, line, -1, &text, DT_CENTER | DT_SINGLELINE);
  SetTextColor(memory, RGB(160, 150, 130));
  RECT note = {0, h - h / 10, w, h};
  DrawTextA(memory, "The first start takes longest; the next ones are quicker.", -1, &note, DT_CENTER | DT_SINGLELINE);
  SelectObject(memory, before);
  BitBlt(screen, 0, 0, w, h, memory, 0, 0, SRCCOPY);
  DeleteObject(big), DeleteObject(small), DeleteObject(back), DeleteObject(gold), DeleteObject(panel);
  SelectObject(memory, old);
  DeleteObject(bitmap);
  DeleteDC(memory);
  ReleaseDC(handle, screen);
}
#else
static void paint_loading(void) {}
#endif

static GLFWwindow *window;
static int shown_aspect_width = 4, shown_aspect_height = 3;
static int frame_width, frame_height;
static int show_fps;
static void update_title(double fps);

// What each keyboard control presses on the keyboard's player's remote. C and Z work the
// Nunchuk's buttons, and by default the same keys work the Classic Controller's R and ZL;
// each attachment reads only its own.
static const uint32_t control_buttons[KEY_CONTROLS] = {
  [KEY_UP] = BUTTON_UP, [KEY_DOWN] = BUTTON_DOWN, [KEY_LEFT] = BUTTON_LEFT, [KEY_RIGHT] = BUTTON_RIGHT,
  [KEY_A] = BUTTON_A, [KEY_B] = BUTTON_B, [KEY_ONE] = BUTTON_ONE, [KEY_TWO] = BUTTON_TWO, [KEY_PLUS] = BUTTON_PLUS,
  [KEY_MINUS] = BUTTON_MINUS, [KEY_HOME] = BUTTON_HOME, [KEY_L] = BUTTON_CLASSIC_L, [KEY_R] = BUTTON_CLASSIC_R,
  [KEY_ZL] = BUTTON_CLASSIC_ZL, [KEY_ZR] = BUTTON_CLASSIC_ZR, [KEY_C] = BUTTON_NUNCHUK_C, [KEY_Z] = BUTTON_NUNCHUK_Z,
};

// Full screen: F11 or Alt+Enter switch, WII_RECOMP_FULLSCREEN=1 starts in it. The whole
// monitor the window is on, at its own mode, so a TV or a game console box shows the game
// alone, above whatever menu started it; the pointer hides there, as the mouse is only a
// remote's pointer. The window comes back where and as big as it was.
static int fullscreen, windowed_x, windowed_y, windowed_width, windowed_height;

static GLFWmonitor *monitor_of_window(void) {
  int count = 0, x, y, width, height;
  GLFWmonitor **monitors = glfwGetMonitors(&count);
  glfwGetWindowPos(window, &x, &y);
  glfwGetWindowSize(window, &width, &height);
  int center_x = x + width / 2, center_y = y + height / 2;
  for (int i = 0; i < count; i++) {
    int mx, my;
    const GLFWvidmode *mode = glfwGetVideoMode(monitors[i]);
    glfwGetMonitorPos(monitors[i], &mx, &my);
    if (mode && center_x >= mx && center_x < mx + mode->width && center_y >= my && center_y < my + mode->height) return monitors[i];
  }
  return glfwGetPrimaryMonitor();
}

static void set_fullscreen(int on) {
  if (on == fullscreen) return;
  if (on) {
    glfwGetWindowPos(window, &windowed_x, &windowed_y);
    glfwGetWindowSize(window, &windowed_width, &windowed_height);
    GLFWmonitor *monitor = monitor_of_window();
    const GLFWvidmode *mode = monitor ? glfwGetVideoMode(monitor) : 0;
    if (!mode) return;
    glfwSetWindowMonitor(window, monitor, 0, 0, mode->width, mode->height, mode->refreshRate);
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_HIDDEN);
  } else {
    glfwSetWindowMonitor(window, 0, windowed_x, windowed_y, windowed_width, windowed_height, GLFW_DONT_CARE);
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
  }
  fullscreen = on;
}

static void on_key(GLFWwindow *from, int key, int scancode, int action, int mods) {
  (void)from; (void)scancode;
  if (action == GLFW_REPEAT && (key == GLFW_KEY_F10 || key == GLFW_KEY_F1 || key == GLFW_KEY_F9)) return;
  if (action == GLFW_PRESS && key == GLFW_KEY_F8) {
    diag_request_report();
    return;
  }
  if (action == GLFW_PRESS && key == GLFW_KEY_F9) {
    show_fps = !show_fps;
    update_title(0);
    return;
  }
  if (action == GLFW_PRESS && (key == GLFW_KEY_F11 || (key == GLFW_KEY_ENTER && (mods & GLFW_MOD_ALT)))) {
    set_fullscreen(!fullscreen);
    return;
  }
  if (action == GLFW_PRESS && (key == GLFW_KEY_F10 || key == GLFW_KEY_F1 || (key == GLFW_KEY_ESCAPE && !overlay_visible()))) {
    overlay_toggle();
    return;
  }
  if (overlay_key(key, action)) return;
  int down = action != GLFW_RELEASE, player = controllers_keyboard_player();
  KeyControl controls[KEY_CONTROLS];
  int count = controllers_controls_for(key, controls, KEY_CONTROLS);
  // The stick keys tilt the Classic Controller's left stick, which games such as Mario
  // Kart steer with, and the Nunchuk's.
  static int stick[4];
  static float lean_x, lean_y;
  for (int i = 0; i < count; i++) {
    KeyControl control = controls[i];
    if (action == GLFW_REPEAT) continue;
    if (control_buttons[control] && player >= 0) input_hold(player, control_buttons[control], down);
    if (control >= KEY_STICK_UP && control <= KEY_STICK_RIGHT && player >= 0) {
      stick[control - KEY_STICK_UP] = down;
      float x = (float)(stick[KEY_STICK_RIGHT - KEY_STICK_UP] - stick[KEY_STICK_LEFT - KEY_STICK_UP]);
      float y = (float)(stick[0] - stick[KEY_STICK_DOWN - KEY_STICK_UP]);
      input_stick(player, x, y);
      input_nunchuk_stick(player, x, y);
    }
    if (control == KEY_SHAKE && down && player >= 0) input_shake(player);
    // The next attachment: none, a Nunchuk, a Classic Controller.
    if (control == KEY_NEXT_ATTACHMENT && down && player >= 0) {
      input_attach(player, (Attachment)((input_attachment(player) + 1) % ATTACHMENT_KINDS));
    }
    if (control == KEY_MOTIONPLUS && down && player >= 0) input_attach_motionplus(player, !input_motionplus(player));
    if (control == KEY_BOARD && down) input_board_toggle();
    if (control == KEY_LEAN_LEFT) lean_x = down ? -0.6f : 0;
    if (control == KEY_LEAN_RIGHT) lean_x = down ? 0.6f : 0;
    if (control == KEY_LEAN_FORWARD) lean_y = down ? 0.6f : 0;
    if (control == KEY_LEAN_BACK) lean_y = down ? -0.6f : 0;
    if (control >= KEY_LEAN_LEFT && control <= KEY_LEAN_BACK) input_board_nudge(lean_x, lean_y);
  }
}

// A control script drives the remote alone, so a stray mouse can't move or click it.
static int scripted(void) { return getenv("WII_RECOMP_CONTROL") != 0; }

static void on_mouse_move(GLFWwindow *from, double x, double y) {
  if (overlay_visible()) {
    int ww, wh, fw, fh;
    glfwGetWindowSize(from, &ww, &wh);
    glfwGetFramebufferSize(from, &fw, &fh);
    overlay_move(x * fw / (ww ? ww : 1), y * fh / (wh ? wh : 1));
    return;
  }
  if (scripted()) return;
  int width, height;
  glfwGetWindowSize(from, &width, &height);
  // The picture keeps the game's shape inside the window (black bars), so the pointer is
  // measured against the picture, not the whole window.
  double left = 0, top = 0, inner_w = width, inner_h = height;
  const char *shape = getenv("WII_RECOMP_ASPECT");
  if (!(shape && !strcmp(shape, "Fill")) && width > 0 && height > 0) {
    if ((double)width * shown_aspect_height > (double)height * shown_aspect_width) {
      inner_w = (double)height * shown_aspect_width / shown_aspect_height;
      left = (width - inner_w) / 2;
    } else {
      inner_h = (double)width * shown_aspect_height / shown_aspect_width;
      top = (height - inner_h) / 2;
    }
  }
  float px = (float)((x - left) / inner_w * 2 - 1), py = (float)((y - top) / inner_h * 2 - 1);
  if (px < -1) px = -1;
  if (px > 1) px = 1;
  if (py < -1) py = -1;
  if (py > 1) py = 1;
  int player = controllers_mouse_player();
  if (getenv("WII_RECOMP_MOUSE_LOG")) fprintf(stderr, "mouse: pointer %.3f %.3f player %d window %dx%d picture %.1f %.1f %.1f %.1f at %.1f %.1f\n", px, py, player, width, height, left, top, inner_w, inner_h, x, y);
  if (player >= 0 && controllers_player(player)->pointer & POINTER_MOUSE) {
    input_pointer(player, px, py);
  }
}

static void on_mouse_button(GLFWwindow *from, int button, int action, int mods) {
  (void)mods;
  if (overlay_visible()) {
    double x, y;
    int ww, wh, fw, fh;
    glfwGetCursorPos(from, &x, &y);
    glfwGetWindowSize(from, &ww, &wh);
    glfwGetFramebufferSize(from, &fw, &fh);
    overlay_click(x * fw / (ww ? ww : 1), y * fh / (wh ? wh : 1), button, action);
    return;
  }
  if (scripted()) return;
  int player = controllers_mouse_player();
  if (getenv("WII_RECOMP_MOUSE_LOG")) fprintf(stderr, "mouse: button %d %s player %d\n", button, action == GLFW_PRESS ? "down" : "up", player);
  if (player >= 0 && button == GLFW_MOUSE_BUTTON_LEFT) input_hold(player, BUTTON_A, action == GLFW_PRESS);
  if (player >= 0 && button == GLFW_MOUSE_BUTTON_RIGHT) input_hold(player, BUTTON_B, action == GLFW_PRESS);
}

// A Mac slows down a program whose window is covered or out of sight, which stretches
// the game's waits from milliseconds to a tenth of a second and drops it to 10 fps.
// A game keeps its own time with sound playing, as a console does, so it says so.
static void stay_awake(void) {
#ifdef __APPLE__
  // NSActivityUserInitiatedAllowingIdleSystemSleep and NSActivityLatencyCritical.
  const unsigned long long ACTIVITY_USER_INITIATED = 0x00FFFFFFULL & ~(1ULL << 20), ACTIVITY_LATENCY_CRITICAL = 0xFF00000000ULL;
  id info = ((id (*)(id, SEL))objc_msgSend)((id)objc_getClass("NSProcessInfo"), sel_registerName("processInfo"));
  id reason = ((id (*)(id, SEL, const char *))objc_msgSend)((id)objc_getClass("NSString"), sel_registerName("stringWithUTF8String:"), "running a game");
  id activity = ((id (*)(id, SEL, unsigned long long, id))objc_msgSend)(info, sel_registerName("beginActivityWithOptions:reason:"),
                                                                       ACTIVITY_USER_INITIATED | ACTIVITY_LATENCY_CRITICAL, reason);
  ((id (*)(id, SEL))objc_msgSend)(activity, sel_registerName("retain"));  // Held for as long as the program runs.
#endif
}

void window_create(void) {
#ifdef GX_WITH_VULKAN
  // GLFW looks for the Vulkan loader on its own, and on the Mac it doesn't find
  // Homebrew's, so it's handed the one the console is linked with. GLFW 3.3, which
  // Ubuntu 24.04 still ships, has no such call and finds the system's loader itself.
#if GLFW_VERSION_MAJOR > 3 || (GLFW_VERSION_MAJOR == 3 && GLFW_VERSION_MINOR >= 4)
  glfwInitVulkanLoader(vkGetInstanceProcAddr);
#endif
#endif
  if (!glfwInit()) { fprintf(stderr, "stop: no window system\n"); exit(10); }
  stay_awake();
  overlay_init();
  gx_backend_choose();
  gx_backend->window_prepare();
  glfwWindowHint(GLFW_COCOA_RETINA_FRAMEBUFFER, GLFW_FALSE);  // The game draws 640x456; 4x the pixels adds cost, not detail.
  // The console's own setting says whether the TV is widescreen (IPL.AR), and games draw
  // for it, so the window has that shape and keeps it when resized.
  uint8_t widescreen = 0;
  files_system_setting("IPL.AR", &widescreen, 1);
  int aspect_width = widescreen ? 16 : 4, aspect_height = widescreen ? 9 : 3;
  window = glfwCreateWindow(WINDOW_HEIGHT * aspect_width / aspect_height, WINDOW_HEIGHT, WINDOW_TITLE, 0, 0);
  if (!window) { fprintf(stderr, "stop: no window\n"); exit(10); }
  shown_aspect_width = aspect_width;
  shown_aspect_height = aspect_height;
  glfwSetKeyCallback(window, on_key);
  loading_since = loading_stage_since = glfwGetTime();
  {
    FILE *file = fopen("boot-seconds.txt", "r");
    if (file) {
      if (fscanf(file, "%lf", &last_boot_seconds) != 1) last_boot_seconds = 0;
      fclose(file);
    }
  }
  window_loading("Starting the console", 5);
  glfwSetCursorPosCallback(window, on_mouse_move);
  glfwSetMouseButtonCallback(window, on_mouse_button);
  gx_backend->window_ready(window);
  // WII_RECOMP_FRONT=1 brings the window to the front as it opens, for a game started by
  // a tool rather than by hand: a Mac slows a program whose window isn't the one in use.
  const char *front = getenv("WII_RECOMP_FRONT");
  if (front && front[0] && front[0] != '0') glfwFocusWindow(window);
  const char *wanted = getenv("WII_RECOMP_FULLSCREEN");
  if (wanted && wanted[0] && wanted[0] != '0') set_fullscreen(1);
}

struct GLFWwindow *window_handle(void) { return window; }

void window_aspect(int *width, int *height) { *width = shown_aspect_width; *height = shown_aspect_height; }

void window_refresh_size(void) { glfwGetFramebufferSize(window, &frame_width, &frame_height); }

void window_size(int *width, int *height) {
  if (!frame_width) window_refresh_size();
  *width = frame_width;
  *height = frame_height;
}

// Closing the window is pressing the power button: the program turns the console off
// its own way, writing what it needs to. One that doesn't listen, or takes too long,
// has its power cut, with open files written out as IOS would.
//
// SIGTERM and SIGINT press it too, so a computer that is only the console (such as a
// Raspberry Pi started by recomp/tools/pi_setup.sh) turns off as the Wii does when the
// system stops it. The window wakes every 50 ms at most to see the flag; a second signal
// is the system's default, which ends the console at once.
static volatile sig_atomic_t stop_signal;

// The frame rate in the title (F9 or the settings turn it on and off) and the settings
// file's live parts, checked about once a second: volume, the frame rate display and
// fullscreen. The rest of the settings take hold the next time a game starts.
static _Atomic unsigned frames_shown;

void window_frame_shown(void) {
  if (!atomic_exchange(&loading_done, 1)) {
    FILE *file = fopen("boot-seconds.txt", "w");
    if (file) fprintf(file, "%.1f\n", glfwGetTime() - loading_since), fclose(file);
  }
  atomic_fetch_add_explicit(&frames_shown, 1, memory_order_relaxed);
}

static void update_title(double fps) {
  char title[96];
  if (show_fps) snprintf(title, sizeof title, "%s %s - %.0f FPS", WINDOW_TITLE, APP_VERSION, fps);
  else snprintf(title, sizeof title, "%s %s", WINDOW_TITLE, APP_VERSION);
  glfwSetWindowTitle(window, title);
}

static _Atomic int settings_dirty;
void window_settings_changed(void) { atomic_store(&settings_dirty, 1); }

static void watch_settings(double now, double fps) {
  static double next_check, last_fps = -1;
  static LauncherSettings seen;
  static int have_seen;
  if (now < next_check && !atomic_exchange(&settings_dirty, 0)) return;
  next_check = now + 1;
  if (!have_seen) {
    launcher_load(&seen);
    const char *asked = getenv("WII_RECOMP_FPS");
    show_fps = asked ? asked[0] != '0' : seen.show_fps;
    have_seen = 1;
  } else {
    LauncherSettings now_settings;
    launcher_load(&now_settings);
    if (now_settings.volume != seen.volume) audio_set_volume(now_settings.volume);
    if (now_settings.show_fps != seen.show_fps) show_fps = now_settings.show_fps;
    if (now_settings.fullscreen != seen.fullscreen) set_fullscreen(now_settings.fullscreen);
    if (strcmp(now_settings.attachment, seen.attachment)) {
      Attachment kind;
      int player = controllers_keyboard_player();
      if (player >= 0 && input_attachment_named(now_settings.attachment, &kind)) input_attach(player, kind);
    }
    setenv("WII_RECOMP_ASPECT", now_settings.aspect, 1);
    seen = now_settings;
  }
  if (show_fps || last_fps >= 0) update_title(fps);
  last_fps = show_fps ? fps : -1;
}

static void tick_title(void) {
  static double since, fps;
  static unsigned before;
  double now = glfwGetTime();
  if (now - since >= 0.5) {
    unsigned count = atomic_load_explicit(&frames_shown, memory_order_relaxed);
    fps = (count - before) / (now - since);
    before = count;
    since = now;
    if (show_fps) update_title(fps);
  }
  watch_settings(now, fps);
}

static void on_stop_signal(int number) {
  stop_signal = number;
  signal(number, SIG_DFL);
}

void window_run(void) {
  signal(SIGTERM, on_stop_signal);
  signal(SIGINT, on_stop_signal);
  while (!glfwWindowShouldClose(window) && !stop_signal) {
    glfwWaitEventsTimeout(pads_wait_seconds() < 0.25 ? pads_wait_seconds() : 0.25);
    if (!atomic_load(&loading_done)) paint_loading();
    pads_poll();
    tick_title();
  }
  if (stop_signal) fprintf(stderr, "console: asked to stop (signal %d)\n", (int)stop_signal);
  else fprintf(stderr, "console: the window was asked to close\n");  // By the window system: its close button, or a program closing it.
  if (power_button_press()) {
    fprintf(stderr, "console: the power button is pressed\n");
    for (double until = glfwGetTime() + POWER_OFF_SECONDS; glfwGetTime() < until;) {
      glfwWaitEventsTimeout(0.05);
      pads_poll();
    }
    fprintf(stderr, "console: the program didn't turn off within %d seconds\n", POWER_OFF_SECONDS);
  }
  console_power_off("off");
}
