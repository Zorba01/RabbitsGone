// The in-game settings menu, drawn with GDI into a bitmap that the Vulkan present path
// copies over the window. See overlay.h.
#include <windows.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include "launcher.h"
#include "overlay.h"
#include "version.h"

enum { PANEL_W = 780, PANEL_H = 520, TAB_Y = 64, TAB_H = 36, ROW_Y = 124, ROW_H = 46, VALUE_X = 400, VALUE_W = 340, TABS = 4, MAX_ROWS = 7 };

enum { TAB_GRAPHICS, TAB_AUDIO, TAB_CONTROLS, TAB_MISC };
enum { I_SCALE, I_ASPECT, I_FULLSCREEN, I_VSYNC, I_FPS, I_AA, I_ANISO, I_VOLUME, I_BUFFER, I_ATTACH, I_SHAKE, I_CONTROLS_FILE, I_RESET, I_FOLDER, I_CLOSE };

typedef struct { int id; const char *label; int restart; } Row;

static const char *const tab_names[TABS] = {"Graphics", "Audio", "Controls", "Misc"};
static const Row rows[TABS][MAX_ROWS] = {
  {{I_SCALE, "Resolution scale", 1}, {I_ASPECT, "Screen shape", 1}, {I_FULLSCREEN, "Fullscreen", 0}, {I_VSYNC, "Vertical sync", 1}, {I_FPS, "Frame rate in the title", 0}, {I_AA, "Anti-aliasing", 1}, {I_ANISO, "Texture sharpness (anisotropic)", 1}},
  {{I_VOLUME, "Master volume", 0}, {I_BUFFER, "Audio buffer (ms)", 1}},
  {{I_ATTACH, "Remote attachment", 0}, {I_SHAKE, "Shake the remote", 0}, {I_CONTROLS_FILE, "Edit keys and pads...", 0}},
  {{I_RESET, "Reset all to defaults", 0}, {I_FOLDER, "Open the game folder", 0}, {I_CLOSE, "Close the menu", 0}},
};
static const int row_count[TABS] = {7, 2, 3, 3};

static const char *const scales[] = {"1", "3/2", "2", "5/2", "3", "4", "5", "6"}, *const scale_names[] = {"1x", "1.5x", "2x", "2.5x", "3x", "4x", "5x", "6x (about 4K)"};
static const char *const aspects[] = {"16:9", "4:3", "Fill"}, *const syncs[] = {"on", "off", "mailbox"};
static const char *const buffers[] = {"60", "100", "150", "200", "300", "400"}, *const attachments[] = {"nunchuk", "classic", "none"};
static const char *const aa_modes[] = {"Off", "2x", "4x"}, *const aniso_modes[] = {"Off", "2x", "4x", "8x", "16x"};

static CRITICAL_SECTION lock;
static int ready, shown, tab, row, dirty = 1, hover_tab = -1;
static LauncherSettings settings;
static char note[96];
static HDC dc;
static HBITMAP bitmap;
static int bitmap_w, bitmap_h;
static double scale = 1;
static uint32_t *pixels;
static HFONT font_big, font_normal, font_small;

void overlay_init(void) {
  if (ready) return;
  InitializeCriticalSection(&lock);
  ready = 1;
}

static void make_bitmap(int width, int height) {
  if (dc && width == bitmap_w && height == bitmap_h) return;
  if (!dc) {
    HDC screen = GetDC(0);
    dc = CreateCompatibleDC(screen);
    ReleaseDC(0, screen);
    SetGraphicsMode(dc, GM_ADVANCED);
  }
  BITMAPINFO info = {{sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB}};
  HBITMAP made = CreateDIBSection(dc, &info, DIB_RGB_COLORS, (void **)&pixels, 0, 0);
  SelectObject(dc, made);
  if (bitmap) DeleteObject(bitmap);
  bitmap = made;
  bitmap_w = width;
  bitmap_h = height;
  if (font_big) return;
  font_big = CreateFontA(-30, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, "Segoe UI");
  font_normal = CreateFontA(-20, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, "Segoe UI");
  font_small = CreateFontA(-15, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, "Segoe UI");
  SetBkMode(dc, TRANSPARENT);
}

static int index_of(const char *const *list, int count, const char *value) {
  for (int i = 0; i < count; i++) if (!strcmp(list[i], value)) return i;
  return 0;
}

static void cycle(char *to, size_t size, const char *const *list, int count, int step) {
  int at = (index_of(list, count, to) + step + count) % count;
  snprintf(to, size, "%s", list[at]);
}

static void value_text(int id, char *out, size_t size) {
  switch (id) {
  case I_SCALE: snprintf(out, size, "%s", scale_names[index_of(scales, 8, settings.scale)]); break;
  case I_ASPECT: snprintf(out, size, "%s", settings.aspect); break;
  case I_FULLSCREEN: snprintf(out, size, "%s", settings.fullscreen ? "On" : "Off"); break;
  case I_VSYNC: snprintf(out, size, "%s", settings.vsync); break;
  case I_FPS: snprintf(out, size, "%s", settings.show_fps ? "On" : "Off"); break;
  case I_AA: snprintf(out, size, "%s", settings.aa); break;
  case I_ANISO: snprintf(out, size, "%s", settings.aniso); break;
  case I_VOLUME: snprintf(out, size, "%d%%", settings.volume); break;
  case I_BUFFER: snprintf(out, size, "%s", settings.audio_buffer); break;
  case I_ATTACH: snprintf(out, size, "%s", settings.attachment); break;
  case I_SHAKE: snprintf(out, size, "Q key"); break;
  default: out[0] = 0;
  }
}

static int is_action(int id) { return id == I_CONTROLS_FILE || id == I_RESET || id == I_FOLDER || id == I_CLOSE || id == I_SHAKE; }

static void save(void) {
  launcher_save(&settings);
  setenv("WII_RECOMP_ASPECT", settings.aspect, 1);
  window_settings_changed();
}

static void open_in_folder(const char *name) {
  char folder[MAX_PATH], path[MAX_PATH * 2];
  if (!launcher_app_folder(folder, sizeof folder)) return;
  if (name) snprintf(path, sizeof path, "%s\\%s", folder, name);
  else snprintf(path, sizeof path, "%s", folder);
  ShellExecuteA(0, "open", path, 0, folder, SW_SHOW);
}

static void close_menu(void) { shown = 0; }

// step is -1 or +1 for left and right, 0 for Enter or a click on an action.
static void change(int id, int step) {
  int s = step ? step : 1;
  note[0] = 0;
  switch (id) {
  case I_SCALE: cycle(settings.scale, sizeof settings.scale, scales, 8, s); break;
  case I_ASPECT: cycle(settings.aspect, sizeof settings.aspect, aspects, 3, s); break;
  case I_FULLSCREEN: settings.fullscreen = !settings.fullscreen; break;
  case I_VSYNC: cycle(settings.vsync, sizeof settings.vsync, syncs, 3, s); break;
  case I_FPS: settings.show_fps = !settings.show_fps; break;
  case I_AA: cycle(settings.aa, sizeof settings.aa, aa_modes, 3, s); break;
  case I_ANISO: cycle(settings.aniso, sizeof settings.aniso, aniso_modes, 5, s); break;
  case I_VOLUME:
    settings.volume += s * 10;
    if (settings.volume < 0) settings.volume = 0;
    if (settings.volume > 200) settings.volume = 200;
    break;
  case I_BUFFER: cycle(settings.audio_buffer, sizeof settings.audio_buffer, buffers, 6, s); break;
  case I_ATTACH: cycle(settings.attachment, sizeof settings.attachment, attachments, 3, s); break;
  case I_SHAKE: snprintf(note, sizeof note, "Hold or tap Q in the game. Change keys in controllers.ini."); dirty = 1; return;
  case I_CONTROLS_FILE: open_in_folder("controllers.ini"); return;
  case I_FOLDER: open_in_folder(0); return;
  case I_RESET: {
    char last[sizeof settings.last_folder];
    snprintf(last, sizeof last, "%s", settings.last_folder);
    launcher_defaults(&settings);
    snprintf(settings.last_folder, sizeof settings.last_folder, "%s", last);
    snprintf(note, sizeof note, "All settings are back to their defaults.");
    break;
  }
  case I_CLOSE: close_menu(); return;
  }
  save();
  dirty = 1;
}

int overlay_visible(void) { return shown; }

void overlay_toggle(void) {
  EnterCriticalSection(&lock);
  shown = !shown;
  if (getenv("WII_RECOMP_OVERLAY_DEBUG")) fprintf(stderr, "overlay toggled %d\n", shown);
  if (shown) {
    launcher_load(&settings);
    row = 0;
    note[0] = 0;
  }
  dirty = 1;
  LeaveCriticalSection(&lock);
}

int overlay_key(int key, int action) {
  EnterCriticalSection(&lock);
  int used = shown;
  if (shown && action != GLFW_RELEASE) {
    int id = rows[tab][row].id;
    switch (key) {
    case GLFW_KEY_ESCAPE: case GLFW_KEY_F10: case GLFW_KEY_F1: close_menu(); break;
    case GLFW_KEY_UP: row = (row + row_count[tab] - 1) % row_count[tab]; break;
    case GLFW_KEY_DOWN: row = (row + 1) % row_count[tab]; break;
    case GLFW_KEY_LEFT: change(id, -1); break;
    case GLFW_KEY_RIGHT: change(id, 1); break;
    case GLFW_KEY_ENTER: case GLFW_KEY_KP_ENTER: case GLFW_KEY_SPACE: change(id, 0); break;
    case GLFW_KEY_TAB: case GLFW_KEY_PAGE_DOWN: tab = (tab + 1) % TABS; row = 0; break;
    case GLFW_KEY_PAGE_UP: tab = (tab + TABS - 1) % TABS; row = 0; break;
    }
    dirty = 1;
  }
  LeaveCriticalSection(&lock);
  return used;
}

static int panel_x, panel_y;

static int row_at(double y) {
  double inside = (y - panel_y) / scale - ROW_Y;
  if (inside < 0) return -1;
  int at = (int)(inside / ROW_H);
  return at >= 0 && at < row_count[tab] ? at : -1;
}

int overlay_click(double x, double y, int button, int action) {
  EnterCriticalSection(&lock);
  int used = shown;
  if (shown && button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_PRESS) {
    double px = (x - panel_x) / scale, py = (y - panel_y) / scale;
    if (py >= TAB_Y && py < TAB_Y + TAB_H && px >= 24 && px < 24 + TABS * 150) {
      tab = (int)((px - 24) / 150);
      row = 0;
    } else {
      int at = row_at(y);
      if (at >= 0) {
        row = at;
        int id = rows[tab][at].id;
        if (id == I_VOLUME && px >= VALUE_X + 30 && px <= VALUE_X + VALUE_W - 30) {
          settings.volume = (int)((px - VALUE_X - 30) * 200 / (VALUE_W - 60)) / 10 * 10;
          if (settings.volume > 200) settings.volume = 200;
          save();
        } else if (is_action(id) || px >= VALUE_X + VALUE_W / 2) {
          change(id, is_action(id) ? 0 : 1);
        } else if (px >= VALUE_X) {
          change(id, -1);
        }
      } else if (px < 0 || px >= PANEL_W || py < 0 || py >= PANEL_H) {
        close_menu();
      }
    }
    dirty = 1;
  }
  LeaveCriticalSection(&lock);
  return used;
}

void overlay_move(double x, double y) {
  EnterCriticalSection(&lock);
  if (shown) {
    int at = row_at(y), tab_hover = -1;
    double px = (x - panel_x) / scale, py = (y - panel_y) / scale;
    if (py >= TAB_Y && py < TAB_Y + TAB_H && px >= 24 && px < 24 + TABS * 150) tab_hover = (int)((px - 24) / 150);
    if (at >= 0 && at != row) { row = at; dirty = 1; }
    if (tab_hover != hover_tab) { hover_tab = tab_hover; dirty = 1; }
  }
  LeaveCriticalSection(&lock);
}

#define GOLD RGB(232, 178, 52)
#define PANEL RGB(22, 20, 28)

static void fill(int x, int y, int w, int h, COLORREF color) {
  RECT box = {x, y, x + w, y + h};
  HBRUSH brush = CreateSolidBrush(color);
  FillRect(dc, &box, brush);
  DeleteObject(brush);
}

static void text(HFONT font, COLORREF color, const char *string, int x, int y, int w, int h, UINT flags) {
  RECT box = {x, y, x + w, y + h};
  SelectObject(dc, font);
  SetTextColor(dc, color);
  DrawTextA(dc, string, -1, &box, flags | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
}

static void draw(void) {
  XFORM transform = {(FLOAT)scale, 0, 0, (FLOAT)scale, 0, 0};
  SetWorldTransform(dc, &transform);
  fill(0, 0, PANEL_W, PANEL_H, PANEL);
  fill(0, 0, PANEL_W, 4, GOLD);
  fill(0, PANEL_H - 2, PANEL_W, 2, GOLD);
  fill(0, 0, 2, PANEL_H, RGB(60, 52, 40));
  fill(PANEL_W - 2, 0, 2, PANEL_H, RGB(60, 52, 40));
  text(font_big, GOLD, "Settings", 24, 14, 300, 40, DT_LEFT);
  char version[48];
  snprintf(version, sizeof version, "Rabbits Gone %s", APP_VERSION);
  text(font_small, RGB(150, 140, 120), version, PANEL_W - 24 - 240, 20, 240, 30, DT_RIGHT);
  for (int i = 0; i < TABS; i++) {
    int x = 24 + i * 150;
    fill(x, TAB_Y, 144, TAB_H, i == tab ? RGB(60, 48, 24) : i == hover_tab ? RGB(40, 36, 44) : RGB(32, 29, 40));
    if (i == tab) fill(x, TAB_Y + TAB_H - 3, 144, 3, GOLD);
    text(font_normal, i == tab ? GOLD : RGB(200, 192, 176), tab_names[i], x, TAB_Y, 144, TAB_H, DT_CENTER);
  }
  for (int i = 0; i < row_count[tab]; i++) {
    const Row *item = &rows[tab][i];
    int y = ROW_Y + i * ROW_H;
    int selected = i == row;
    fill(24, y, PANEL_W - 48, ROW_H - 6, selected ? RGB(52, 42, 24) : RGB(30, 27, 37));
    if (selected) fill(24, y, 4, ROW_H - 6, GOLD);
    char label[64], value[48];
    snprintf(label, sizeof label, "%s%s", item->label, item->restart ? " *" : "");
    text(font_normal, selected ? RGB(255, 236, 190) : RGB(214, 206, 190), label, 44, y, 340, ROW_H - 6, DT_LEFT);
    value_text(item->id, value, sizeof value);
    if (item->id == I_VOLUME) {
      int bar_x = VALUE_X + 30, bar_w = VALUE_W - 60;
      fill(bar_x, y + 17, bar_w, 6, RGB(70, 64, 56));
      fill(bar_x, y + 17, bar_w * settings.volume / 200, 6, GOLD);
      text(font_small, RGB(200, 192, 176), value, VALUE_X + VALUE_W - 30, y, 60, ROW_H - 6, DT_LEFT);
    } else if (!is_action(item->id) || item->id == I_SHAKE) {
      text(font_normal, GOLD, "<", VALUE_X, y, 30, ROW_H - 6, DT_CENTER);
      text(font_normal, RGB(255, 255, 255), value, VALUE_X + 30, y, VALUE_W - 60, ROW_H - 6, DT_CENTER);
      text(font_normal, GOLD, ">", VALUE_X + VALUE_W - 30, y, 30, ROW_H - 6, DT_CENTER);
    } else {
      text(font_normal, GOLD, "Enter", VALUE_X, y, VALUE_W, ROW_H - 6, DT_RIGHT);
    }
  }
  if (note[0]) text(font_small, GOLD, note, 24, PANEL_H - 96, PANEL_W - 48, 24, DT_LEFT);
  text(font_small, RGB(150, 140, 120), "* takes effect the next time the game starts. Everything else applies now and is saved.", 24, PANEL_H - 72, PANEL_W - 48, 24, DT_LEFT);
  text(font_small, RGB(150, 140, 120), "Arrows or mouse: choose and change   Tab: next page   Enter: press   Esc / F10: close", 24, PANEL_H - 44, PANEL_W - 48, 24, DT_LEFT);
}

const uint32_t *overlay_image(int window_width, int window_height, int *x, int *y, int *width, int *height) {
  if (!ready) return 0;
  EnterCriticalSection(&lock);
  const uint32_t *result = 0;
  if (shown && window_width >= 320 && window_height >= 220) {
    // The panel takes up to nine tenths of the window, so it follows any size.
    double fit = window_width * 0.9 / PANEL_W, fit_high = window_height * 0.9 / PANEL_H;
    double wanted = fit < fit_high ? fit : fit_high;
    if (wanted > 2) wanted = 2;
    if (wanted != scale) dirty = 1;
    scale = wanted;
    int panel_width = (int)(PANEL_W * scale), panel_height = (int)(PANEL_H * scale);
    if (panel_width != bitmap_w || panel_height != bitmap_h) dirty = 1;
    make_bitmap(panel_width, panel_height);
    panel_x = (window_width - panel_width) / 2;
    panel_y = (window_height - panel_height) / 2;
    if (dirty) {
      draw();
      GdiFlush();
      dirty = 0;
    }
    *x = panel_x;
    *y = panel_y;
    *width = panel_width;
    *height = panel_height;
    result = pixels;
  }
  LeaveCriticalSection(&lock);
  return result;
}
