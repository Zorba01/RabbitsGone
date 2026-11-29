// See diag.h.
#include "diag.h"

#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "debug.h"
#include "gaps.h"
#include "hardware.h"
#include "input.h"
#include "launcher.h"
#include "version.h"

#ifdef _WIN32
#include <windows.h>
#include <direct.h>

static volatile uint64_t last_frame_ms;
static volatile uint64_t frames_total;
static pthread_mutex_t report_lock = PTHREAD_MUTEX_INITIALIZER;
static int game_running;  // Set in the game's process; the launcher's report has no game to look into.

static uint64_t now_ms(void) { return GetTickCount64(); }

void diag_frame(void) {
  last_frame_ms = now_ms();
  frames_total++;
}

static void folder_beside_program(char *out, size_t size, const char *name) {
  char folder[MAX_PATH] = ".";
  launcher_app_folder(folder, sizeof folder);
  snprintf(out, size, "%s\\%s", folder, name);
}

typedef struct { DWORD pid; HWND found; } WindowSearch;

static BOOL CALLBACK each_window(HWND window, LPARAM argument) {
  WindowSearch *s = (WindowSearch *)argument;
  DWORD owner = 0;
  char title[64] = "";
  GetWindowThreadProcessId(window, &owner);
  GetWindowTextA(window, title, sizeof title);
  if (owner == s->pid && IsWindowVisible(window) && !strncmp(title, "Rabbits Gone", 12)) s->found = window;
  return TRUE;
}

static HWND game_window(void) {
  WindowSearch search = {GetCurrentProcessId(), 0};
  EnumWindows(each_window, (LPARAM)&search);
  return search.found;
}

// The window as it is on screen, which still holds the last picture when the game stopped.
static void screenshot(const char *path) {
  HWND window = game_window();
  if (!window) return;
  RECT area;
  POINT origin = {0, 0};
  GetClientRect(window, &area);
  ClientToScreen(window, &origin);
  int width = area.right, height = area.bottom;
  if (width <= 0 || height <= 0) return;
  HDC screen = GetDC(0), memory = CreateCompatibleDC(screen);
  BITMAPINFO info = {{sizeof(BITMAPINFOHEADER), width, height, 1, 24, BI_RGB, 0, 0, 0, 0, 0}};
  void *bits = 0;
  HBITMAP bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, 0, 0);
  if (bitmap) {
    SelectObject(memory, bitmap);
    BitBlt(memory, 0, 0, width, height, screen, origin.x, origin.y, SRCCOPY);
    FILE *file = fopen(path, "wb");
    if (file) {
      size_t row = ((size_t)width * 3 + 3) & ~(size_t)3, size = row * (size_t)height;
      BITMAPFILEHEADER header = {0x4d42, (DWORD)(54 + size), 0, 0, 54};
      fwrite(&header, 1, sizeof header, file);
      fwrite(&info.bmiHeader, 1, sizeof info.bmiHeader, file);
      fwrite(bits, 1, size, file);
      fclose(file);
    }
    DeleteObject(bitmap);
  }
  DeleteDC(memory);
  ReleaseDC(0, screen);
}

static void copy_file(const char *from, const char *to) {
  FILE *in = fopen(from, "rb");
  if (!in) return;
  FILE *out = fopen(to, "wb");
  char buffer[8192];
  size_t got;
  while (out && (got = fread(buffer, 1, sizeof buffer, in)) > 0) fwrite(buffer, 1, got, out);
  if (out) fclose(out);
  fclose(in);
}

// The first and last parts of the run's log. The start has the graphics card and the
// settings the program was given; the end has what happened just before the stop.
static void copy_log_parts(const char *head_path, const char *tail_path) {
  char log[MAX_PATH];
  folder_beside_program(log, sizeof log, "logs\\last-run.log");
  FILE *in = fopen(log, "rb");
  if (!in) return;
  fseek(in, 0, SEEK_END);
  long size = ftell(in);
  const long HEAD = 24 * 1024, TAIL = 256 * 1024;
  char *buffer = malloc(TAIL);
  if (buffer) {
    FILE *out = fopen(head_path, "wb");
    fseek(in, 0, SEEK_SET);
    size_t got = fread(buffer, 1, size < HEAD ? (size_t)size : (size_t)HEAD, in);
    if (out) { fwrite(buffer, 1, got, out); fclose(out); }
    if (size > HEAD) {
      long start = size > TAIL ? size - TAIL : HEAD;
      fseek(in, start, SEEK_SET);
      got = fread(buffer, 1, (size_t)(size - start), in);
      out = fopen(tail_path, "wb");
      if (out) { fwrite(buffer, 1, got, out); fclose(out); }
    }
    free(buffer);
  }
  fclose(in);
}

static void run_hidden(char *command) {
  STARTUPINFOA startup = {sizeof startup};
  PROCESS_INFORMATION process;
  if (CreateProcessA(0, command, 0, 0, FALSE, CREATE_NO_WINDOW, 0, 0, &startup, &process)) {
    WaitForSingleObject(process.hProcess, 30000);
    CloseHandle(process.hProcess);
    CloseHandle(process.hThread);
  }
}

void diag_report(const char *reason, int open_folder) {
  pthread_mutex_lock(&report_lock);
  char root[MAX_PATH], folder[MAX_PATH], path[MAX_PATH + 32];
  time_t now = time(0);
  struct tm *local = localtime(&now);
  char stamp[32];
  strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", local);
  folder_beside_program(root, sizeof root, "diagnostics");
  _mkdir(root);
  snprintf(folder, sizeof folder, "%s\\report-%s", root, stamp);
  _mkdir(folder);

  // What the program knows now goes into the log first, so the log's tail holds it too.
  if (game_running) {
    fprintf(stderr, "diag: report '%s' after %llu pictures\n", reason, (unsigned long long)frames_total);
    interrupts_describe();
    hardware_describe();
    debug_threads();
    gap_describe(stderr);
    fflush(stderr);
  }

  snprintf(path, sizeof path, "%s\\report.txt", folder);
  FILE *report = fopen(path, "w");
  if (report) {
    fprintf(report, "Rabbits Gone %s bug report\nreason: %s\ntime: %s", APP_VERSION, reason, asctime(local));
    uint64_t age = last_frame_ms ? now_ms() - last_frame_ms : 0;
    fprintf(report, "pictures shown: %llu, last one %llu ms ago\n\n", (unsigned long long)frames_total, (unsigned long long)age);
    const char *names[] = {"WII_RECOMP_SCALE", "WII_RECOMP_ASPECT", "WII_RECOMP_VSYNC", "WII_RECOMP_ANISO", "WII_RECOMP_AA",
                           "WII_RECOMP_VERBOSE", "WII_RECOMP_CONTROL", "WII_RECOMP_GAPS_STRICT"};
    fprintf(report, "settings in use (environment):\n");
    for (size_t i = 0; i < sizeof names / sizeof *names; i++) fprintf(report, "  %s=%s\n", names[i], getenv(names[i]) ? getenv(names[i]) : "(not set)");
    if (game_running) {
      fprintf(report, "\nthreads of the game (the game's own system, with where each stands):\n");
      debug_threads_to(report);
      fprintf(report, "\ngaps met so far:\n");
      gap_describe(report);
    } else {
      fprintf(report, "\nMade from the launcher: no game was running, so there are no thread details. Include what you were doing when it went wrong.\n");
    }
    fprintf(report, "\nSee log-head.txt (graphics card, start-up) and log-tail.txt (the last lines before this report).\n");
    fclose(report);
  }
  snprintf(path, sizeof path, "%s\\screenshot.bmp", folder);
  screenshot(path);
  char head[MAX_PATH + 32], tail[MAX_PATH + 32];
  snprintf(head, sizeof head, "%s\\log-head.txt", folder);
  snprintf(tail, sizeof tail, "%s\\log-tail.txt", folder);
  copy_log_parts(head, tail);
  char source[MAX_PATH], target[MAX_PATH + 32];
  folder_beside_program(source, sizeof source, LAUNCHER_SETTINGS_FILE);
  snprintf(target, sizeof target, "%s\\%s", folder, LAUNCHER_SETTINGS_FILE);
  copy_file(source, target);
  folder_beside_program(source, sizeof source, "controllers.ini");
  snprintf(target, sizeof target, "%s\\controllers.ini", folder);
  copy_file(source, target);

  char command[3 * MAX_PATH];
  snprintf(command, sizeof command, "tar.exe -a -c -f \"%s\\report-%s.zip\" -C \"%s\" \"report-%s\"", root, stamp, root, stamp);
  run_hidden(command);
  fprintf(stderr, "diag: report written to %s\n", folder);
  if (open_folder) ShellExecuteA(0, "open", root, 0, 0, SW_SHOW);
  pthread_mutex_unlock(&report_lock);
}

// WII_RECOMP_AUTOSTART=1 plays the remote through the language, title, file and name
// screens by itself, for getting to the first level fast. Timed from the first picture.
static unsigned autostart_speed(void) {
  const char *asked = getenv("WII_RECOMP_SPEED");
  return asked && atoi(asked) > 1 ? (unsigned)atoi(asked) : 1;
}

static void step(int seconds_after, const char *a, const char *b) {
  static uint64_t base;
  if (!base) base = now_ms();
  while ((now_ms() - base) * autostart_speed() < (uint64_t)seconds_after * 1000) Sleep(50);
  if (a) input_run_command(a);
  if (b) input_run_command(b);
}

static void *autostart(void *unused) {
  (void)unused;
  while (!frames_total) Sleep(200);
  Sleep(12000 / autostart_speed());
  step(0, "pointer 0.25 0.3", "press a");
  for (int t = 25; t < 70; t += 8) {
    step(t, "hold a", "hold b");
    step(t + 2, "release a", "release b");
  }
  step(76, "pointer -0.03 0.17", "press a");
  step(86, "pointer -0.2 -0.02", "press a");
  step(90, "pointer 0.7 0.42", "hold a");
  step(91, "release a", 0);
  if (getenv("WII_RECOMP_AUTOSTART")[0] == '2') return 0;
  for (int t = 97; t < 160; t += 6) {
    int n = (t - 97) / 6 % 4;
    const char *spots[4] = {"pointer 0.29 -0.70", "pointer 0.72 0.40", "pointer 0.29 -0.70", "pointer 0.68 0.38"};
    step(t, spots[n], "hold a");
    step(t + 2, "release a", 0);
    step(t + 3, "nunchuk accel 3 3 3", "shake");
    step(t + 4, "nunchuk accel 0 0 1", 0);
  }
  // The cutscenes after the lab must not be skipped, so after it the remote is only shaken, and A is pressed seldom.
  for (int t = 160; t < 190; t += 6) {
    step(t, "nunchuk accel 3 3 3", "shake");
    step(t + 1, "nunchuk accel 0 0 1", 0);
  }
  if (getenv("WII_RECOMP_AUTOSTART")[0] == '3') return 0;  // Leaves the cutscenes alone.
  int every = getenv("WII_RECOMP_AUTOSTART")[0] == '4' ? 8 : 30;  // 4: A throughout, as a person would.
  for (int t = 192; t < (every == 8 ? 450 : 240); t += every) {
    step(t, "hold a", 0);
    step(t + 1, "release a", 0);
  }
  return 0;
}

// No picture for this long counts as a hang. A first start takes a while with a black window
// (shaders, the native cache), so until a first picture shows there's a longer allowance.
static void *watchdog(void *unused) {
  (void)unused;
  uint64_t started = now_ms(), seen_frames = 0, reported_at_frame = (uint64_t)-1;
  const char *seconds = getenv("WII_RECOMP_HANG_SECONDS");
  uint64_t limit = (seconds && atoi(seconds) > 0 ? (uint64_t)atoi(seconds) : 10) * 1000;
  int verbose = getenv("WII_RECOMP_VERBOSE") != 0;
  for (;;) {
    Sleep(1000);
    uint64_t now = now_ms(), frames = frames_total;
    if (verbose) fprintf(stderr, "diag: %llu pictures, last %llu ms ago\n", (unsigned long long)frames, (unsigned long long)(last_frame_ms ? now - last_frame_ms : 0));
    uint64_t last = last_frame_ms;
    int stalled = last ? (now > last && now - last > limit) : now - started > 12 * limit;
    if (frames != seen_frames) seen_frames = frames;
    if (stalled && reported_at_frame != frames) {
      reported_at_frame = frames;
      diag_report(last_frame_ms ? "no picture shown (the game stopped)" : "no picture ever shown (stuck while starting)", 0);
    }
  }
  return 0;
}

static void *requested(void *unused) {
  (void)unused;
  diag_report("asked for with F8", 1);
  return 0;
}

void diag_request_report(void) {
  pthread_t thread;
  if (!pthread_create(&thread, 0, requested, 0)) pthread_detach(thread);
}

void diag_start(void) {
  if (game_running) return;
  game_running = 1;
  pthread_t thread;
  if (!pthread_create(&thread, 0, watchdog, 0)) pthread_detach(thread);
  if (getenv("WII_RECOMP_AUTOSTART") && !pthread_create(&thread, 0, autostart, 0)) pthread_detach(thread);
}

#else
void diag_frame(void) {}
void diag_start(void) {}
void diag_request_report(void) {}
void diag_report(const char *reason, int open_folder) { (void)reason; (void)open_folder; }
#endif
