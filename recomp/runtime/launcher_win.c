// The launcher window, for Windows: pick a disc image, build the game from it, change the
// settings, press Play. It runs inside RabbitsGone.exe when that is opened with no game.
// Everything it decides lives in launcher_settings.c, so a Linux or Android launcher only
// needs its own window code; see docs/platforms.md.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "launcher.h"
#include "version.h"

#define WM_LOG (WM_APP + 1)
#define WM_FINISHED (WM_APP + 2)
#define WM_PACKDONE (WM_APP + 3)
#define BACKUPS_KEPT 10

enum {
  ID_TABS = 100, ID_LIST, ID_PLAY, ID_PATH, ID_BROWSE, ID_ADD, ID_STATUS, ID_PROGRESS, ID_LOG,
  ID_SCALE, ID_ASPECT, ID_VSYNC, ID_ATTACH, ID_FULLSCREEN, ID_SHADERS, ID_BACKUPS, ID_AUTOPLAY,
  ID_FPS, ID_PACK, ID_AUDIO_BUFFER, ID_VOLUME, ID_VOLUME_TEXT, ID_CONTROLS, ID_FOLDER, ID_SAVE, ID_SAVED, ID_ABOUT_TEXT,
  ID_PACK_COLLECT, ID_PACK_BUILD, ID_PACK_INFO, ID_PACK_BAR,
  ID_NAV, ID_NAV_PLAY = ID_NAV, ID_NAV_SETTINGS, ID_NAV_ABOUT, ID_STEAM
};
enum { TAB_PLAY, TAB_SETTINGS, TAB_ABOUT };
static int start_tab = TAB_PLAY, current_tab = TAB_PLAY;

#define BANNER_HEIGHT 212
#define SIDEBAR_WIDTH 184
static HWND window;
static HFONT font, big_font, small_font;
static HBRUSH dark_brush, panel_brush;
static HBITMAP banner;

// The launcher's look: dark, with the gold of the artwork.
#define COLOR_BACK RGB(21, 21, 28)
#define COLOR_PANEL RGB(36, 33, 42)
#define COLOR_TEXT RGB(240, 236, 226)
#define COLOR_DIM RGB(160, 150, 130)
#define COLOR_ACCENT RGB(232, 181, 58)
static LauncherSettings settings;
static char folder[MAX_PATH];
static volatile LONG busy;
#define DESIGN_WIDTH 960
static int shift_x;
static struct { HWND handle; int tab, x, y, w, h; } items[128];
static int item_count;

static HWND control(int tab, const char *class_name, const char *text, DWORD style, int x, int y, int w, int h, int id) {
  // A themed checkbox ignores the dark colours, so its label is a separate text.
  if (class_name[0] == 'B' && (style & 0xF) == BS_AUTOCHECKBOX && text[0]) {
    control(tab, "STATIC", text, SS_NOTIFY, x + 24, y + 3, w - 24, 20, 0);
    text = "";
    w = 20;
  }
  HWND handle;
  if (tab >= 0) x += SIDEBAR_WIDTH;
  handle = CreateWindowExA(0, class_name, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h, window, (HMENU)(INT_PTR)id,
                           GetModuleHandleA(0), 0);
  SendMessageA(handle, WM_SETFONT, (WPARAM)font, 1);
  if (item_count < 128) items[item_count].handle = handle, items[item_count].tab = tab, items[item_count].x = x, items[item_count].y = y, items[item_count].w = w, items[item_count++].h = h;
  return handle;
}

static HWND item(int id) { return GetDlgItem(window, id); }

static void show_tab(int tab) {
  current_tab = tab;
  for (int i = 0; i < item_count; i++) ShowWindow(items[i].handle, items[i].tab < 0 || items[i].tab == tab ? SW_SHOW : SW_HIDE);
  for (int id = ID_NAV_PLAY; id <= ID_NAV_ABOUT; id++) InvalidateRect(item(id), 0, TRUE);
}

static void path_in_folder(char *out, size_t size, const char *name) { snprintf(out, size, "%s\\%s", folder, name); }

// ---- the games ---------------------------------------------------------------

static void refresh_games(void) {
  char pattern[MAX_PATH];
  WIN32_FIND_DATAA data;
  SendMessageA(item(ID_LIST), LB_RESETCONTENT, 0, 0);
  path_in_folder(pattern, sizeof pattern, "games\\*.wrd");
  HANDLE found = FindFirstFileA(pattern, &data);
  if (found != INVALID_HANDLE_VALUE) {
    do {
      char *dot = strrchr(data.cFileName, '.');
      if (dot) *dot = 0;
      SendMessageA(item(ID_LIST), LB_ADDSTRING, 0, (LPARAM)data.cFileName);
    } while (FindNextFileA(found, &data));
    FindClose(found);
  }
  int games = (int)SendMessageA(item(ID_LIST), LB_GETCOUNT, 0, 0);
  if (games) SendMessageA(item(ID_LIST), LB_SETCURSEL, 0, 0);
  EnableWindow(item(ID_PLAY), games > 0);
  if (!games && !busy) SetWindowTextA(item(ID_STATUS), "No game yet: pick your disc image and press Add this game.");
}

// ---- settings -----------------------------------------------------------------

static void combo_fill(int id, const char *const *values, int count, const char *current) {
  HWND box = item(id);
  int chosen = 0;
  for (int i = 0; i < count; i++) {
    SendMessageA(box, CB_ADDSTRING, 0, (LPARAM)values[i]);
    if (!strcmp(values[i], current)) chosen = i;
  }
  SendMessageA(box, CB_SETCURSEL, chosen, 0);
}

static void combo_read(int id, char *out, size_t size) {
  HWND box = item(id);
  int at = (int)SendMessageA(box, CB_GETCURSEL, 0, 0);
  if (at >= 0 && (size_t)SendMessageA(box, CB_GETLBTEXTLEN, at, 0) < size) SendMessageA(box, CB_GETLBTEXT, at, (LPARAM)out);
}

static void settings_collect(void) {
  combo_read(ID_SCALE, settings.scale, sizeof settings.scale);
  combo_read(ID_ASPECT, settings.aspect, sizeof settings.aspect);
  combo_read(ID_VSYNC, settings.vsync, sizeof settings.vsync);
  combo_read(ID_ATTACH, settings.attachment, sizeof settings.attachment);
  settings.fullscreen = IsDlgButtonChecked(window, ID_FULLSCREEN) == BST_CHECKED;
  settings.shader_cache = IsDlgButtonChecked(window, ID_SHADERS) == BST_CHECKED;
  settings.save_backups = IsDlgButtonChecked(window, ID_BACKUPS) == BST_CHECKED;
  settings.auto_play = IsDlgButtonChecked(window, ID_AUTOPLAY) == BST_CHECKED;
  settings.volume = (int)SendMessageA(item(ID_VOLUME), TBM_GETPOS, 0, 0);
  settings.show_fps = IsDlgButtonChecked(window, ID_FPS) == BST_CHECKED;
  combo_read(ID_AUDIO_BUFFER, settings.audio_buffer, sizeof settings.audio_buffer);
  combo_read(ID_PACK, settings.pack_tier, sizeof settings.pack_tier);
}

// ---- playing -------------------------------------------------------------------

static int run_and_wait(char *command_line, const char *directory) {
  STARTUPINFOA startup = {sizeof startup};
  PROCESS_INFORMATION process;
  DWORD code = 1;
  startup.dwFlags = STARTF_USESHOWWINDOW;
  startup.wShowWindow = SW_HIDE;
  if (!CreateProcessA(0, command_line, 0, 0, FALSE, CREATE_NO_WINDOW, 0, directory, &startup, &process)) return -1;
  WaitForSingleObject(process.hProcess, INFINITE);
  GetExitCodeProcess(process.hProcess, &code);
  CloseHandle(process.hProcess);
  CloseHandle(process.hThread);
  return (int)code;
}

static int compare_names(const void *a, const void *b) { return strcmp((const char *)a, (const char *)b); }

// Copies the saves into SaveBackups\<date and time>, and keeps the newest few.
static void back_up_saves(void) {
  char saves[MAX_PATH], backups[MAX_PATH], pattern[MAX_PATH], command[3 * MAX_PATH];
  char names[64][40];
  int count = 0;
  SYSTEMTIME now;
  path_in_folder(saves, sizeof saves, "saves");
  if (GetFileAttributesA(saves) == INVALID_FILE_ATTRIBUTES) return;
  path_in_folder(backups, sizeof backups, "SaveBackups");
  CreateDirectoryA(backups, 0);
  GetLocalTime(&now);
  snprintf(command, sizeof command, "cmd /c robocopy \"%s\" \"%s\\%04d%02d%02d-%02d%02d%02d\" /E /NFL /NDL /NJH /NJS /NP", saves,
           backups, now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond);
  run_and_wait(command, folder);
  snprintf(pattern, sizeof pattern, "%s\\*", backups);
  WIN32_FIND_DATAA data;
  HANDLE found = FindFirstFileA(pattern, &data);
  if (found == INVALID_HANDLE_VALUE) return;
  do {
    if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && data.cFileName[0] != '.' && count < 64) snprintf(names[count++], 40, "%s", data.cFileName);
  } while (FindNextFileA(found, &data));
  FindClose(found);
  qsort(names, count, sizeof names[0], compare_names);
  for (int i = 0; i < count - BACKUPS_KEPT; i++) {
    snprintf(command, sizeof command, "cmd /c rmdir /s /q \"%s\\%s\"", backups, names[i]);
    run_and_wait(command, folder);
  }
}

static void play(void) {
  char name[128], exe[MAX_PATH], logs[MAX_PATH], log_path[MAX_PATH], command[3 * MAX_PATH];
  int at = (int)SendMessageA(item(ID_LIST), LB_GETCURSEL, 0, 0);
  if (at < 0 || busy) return;
  SendMessageA(item(ID_LIST), LB_GETTEXT, at, (LPARAM)name);
  settings_collect();
  launcher_save(&settings);
  if (settings.save_backups) back_up_saves();
  GetModuleFileNameA(0, exe, sizeof exe);
  path_in_folder(logs, sizeof logs, "logs");
  CreateDirectoryA(logs, 0);
  path_in_folder(log_path, sizeof log_path, "logs\\last-run.log");
  SECURITY_ATTRIBUTES inherit = {sizeof inherit, 0, TRUE};
  HANDLE log = CreateFileA(log_path, GENERIC_WRITE, FILE_SHARE_READ, &inherit, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
  STARTUPINFOA startup = {sizeof startup};
  PROCESS_INFORMATION process;
  startup.dwFlags = STARTF_USESTDHANDLES;
  startup.hStdOutput = startup.hStdError = log;
  startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
  snprintf(command, sizeof command, "\"%s\" \"%s\\games\\%s.wrd\"", exe, folder, name);
  if (!CreateProcessA(0, command, 0, 0, TRUE, CREATE_NO_WINDOW, 0, folder, &startup, &process)) {
    MessageBoxA(window, "The game could not be started.", APP_NAME, MB_OK | MB_ICONERROR);
    if (log != INVALID_HANDLE_VALUE) CloseHandle(log);
    return;
  }
  CloseHandle(process.hThread);
  CloseHandle(process.hProcess);
  if (log != INVALID_HANDLE_VALUE) CloseHandle(log);
  DestroyWindow(window);
}

// ---- building a game from a disc image -----------------------------------------------

static void post_log(const char *text) {
  char *copy = _strdup(text);
  if (copy) PostMessageA(window, WM_LOG, 0, (LPARAM)copy);
}

static int msys_file(const char *name) {
  char path[MAX_PATH];
  const char *root = getenv("MSYS2_ROOT");
  snprintf(path, sizeof path, "%s\\clang64\\bin\\%s", root ? root : "C:\\msys64", name);
  return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
}

static int msys_has_clang(void) { return msys_file("clang.exe"); }
static int msys_complete(void) {
  return msys_file("clang.exe") && msys_file("ninja.exe") && msys_file("SDL3.dll") && msys_file("glfw3.dll") && msys_file("shaderc_shared.dll");
}

static int first_match(const char *pattern, const char *folder_of, char *out, size_t size) {
  WIN32_FIND_DATAA data;
  HANDLE found = FindFirstFileA(pattern, &data);
  if (found == INVALID_HANDLE_VALUE) return 0;
  char base[MAX_PATH];
  snprintf(base, sizeof base, "%s", pattern);
  char *slash = strrchr(base, '\\');
  if (slash) *slash = 0;
  snprintf(out, size, "%s\\%s\\python.exe", base, data.cFileName);
  FindClose(found);
  (void)folder_of;
  return GetFileAttributesA(out) != INVALID_FILE_ATTRIBUTES;
}

static int find_python(char *out, size_t size) {
  const char *homes[] = {getenv("LOCALAPPDATA"), getenv("ProgramFiles")};
  const char *tails[] = {"%s\\Programs\\Python\\Python3*", "%s\\Python3*"};
  if (SearchPathA(0, "python.exe", 0, (DWORD)size, out, 0) && !strstr(out, "WindowsApps")) return 1;
  for (int i = 0; i < 2; i++) {
    char pattern[MAX_PATH];
    if (!homes[i]) continue;
    snprintf(pattern, sizeof pattern, tails[i], homes[i]);
    if (first_match(pattern, 0, out, size)) return 1;
  }
  return 0;
}

// Runs a command with its output going to the log. Returns its exit code.
static int run_logged(char *command_line, FILE *file) {
  HANDLE read_end, write_end;
  SECURITY_ATTRIBUTES inherit = {sizeof inherit, 0, TRUE};
  if (!CreatePipe(&read_end, &write_end, &inherit, 0)) return -1;
  SetHandleInformation(read_end, HANDLE_FLAG_INHERIT, 0);
  STARTUPINFOA startup = {sizeof startup};
  PROCESS_INFORMATION process;
  startup.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
  startup.wShowWindow = SW_HIDE;
  startup.hStdOutput = startup.hStdError = write_end;
  startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
  if (!CreateProcessA(0, command_line, 0, 0, TRUE, CREATE_NO_WINDOW, 0, folder, &startup, &process)) {
    CloseHandle(read_end);
    CloseHandle(write_end);
    post_log("That command could not be started.\n");
    return -1;
  }
  CloseHandle(write_end);
  char chunk[2048];
  DWORD got;
  while (ReadFile(read_end, chunk, sizeof chunk - 1, &got, 0) && got) {
    chunk[got] = 0;
    if (file) fwrite(chunk, 1, got, file), fflush(file);
    post_log(chunk);
  }
  CloseHandle(read_end);
  WaitForSingleObject(process.hProcess, INFINITE);
  DWORD code = 1;
  GetExitCodeProcess(process.hProcess, &code);
  CloseHandle(process.hProcess);
  CloseHandle(process.hThread);
  return (int)code;
}

static int step(const char *what, char *command_line, FILE *file) {
  char heading[256];
  snprintf(heading, sizeof heading, "\n== %s\n", what);
  post_log(heading);
  int code = run_logged(command_line, file);
  if (code) {
    snprintf(heading, sizeof heading, "\n%s failed (exit code %d).\n", what, code);
    post_log(heading);
  }
  return code == 0;
}

static DWORD WINAPI build_game(LPVOID argument) {
  char *image = argument, python[MAX_PATH] = "", command[3 * MAX_PATH], log_path[MAX_PATH];
  const char *root = getenv("MSYS2_ROOT");
  int ok = 0;
  char logs[MAX_PATH];
  path_in_folder(logs, sizeof logs, "logs");
  CreateDirectoryA(logs, 0);
  path_in_folder(log_path, sizeof log_path, "logs\\launcher.log");
  FILE *file = fopen(log_path, "wb");

  int have_python = find_python(python, sizeof python), have_msys = msys_has_clang();
  if (!have_python || !have_msys) {
    int pick = MessageBoxA(window,
                           "Building the game needs free tools that are not installed yet:\n\n"
                           "  Python 3, and the MSYS2 compiler.\n\n"
                           "Install them now with winget? This downloads a few hundred MB, and Windows may ask for permission.",
                           APP_NAME, MB_YESNO | MB_ICONQUESTION);
    if (pick != IDYES) goto finished;
    if (!have_python &&
        !step("Installing Python", strcpy(command, "winget install -e --id Python.Python.3.12 --accept-source-agreements --accept-package-agreements --silent"), file))
      goto finished;
    if (!have_msys &&
        !step("Installing MSYS2", strcpy(command, "winget install -e --id MSYS2.MSYS2 --accept-source-agreements --accept-package-agreements --silent"), file))
      goto finished;
  }
  if (!msys_complete()) {
    snprintf(command, sizeof command,
             "\"%s\\usr\\bin\\bash.exe\" -lc \"pacman -S --noconfirm --needed mingw-w64-clang-x86_64-clang mingw-w64-clang-x86_64-lld "
             "mingw-w64-clang-x86_64-ninja mingw-w64-clang-x86_64-glfw mingw-w64-clang-x86_64-sdl3 mingw-w64-clang-x86_64-vulkan-headers "
             "mingw-w64-clang-x86_64-vulkan-loader mingw-w64-clang-x86_64-shaderc\"",
             root ? root : "C:\\msys64");
    if (!step("Installing the compiler and libraries (a few minutes)", command, file)) goto finished;
  }
  if (!find_python(python, sizeof python)) {
    post_log("\nPython is still not found. Close the launcher and open it again, then retry.\n");
    goto finished;
  }
  snprintf(command, sizeof command, "\"%s\" -u \"%s\\recomp\\tools\\add_game.py\" \"%s\" --virtual-input --fifo-breakpoints", python, folder, image);
  ok = step("Converting and building the game", command, file);

finished:
  if (file) fclose(file);
  free(image);
  PostMessageA(window, WM_FINISHED, ok, 0);
  return 0;
}

// ---- the Enhanced Pack ----------------------------------------------------------------

static void folder_stats(const char *path, unsigned *files, unsigned long long *bytes) {
  char pattern[MAX_PATH];
  WIN32_FIND_DATAA found;
  snprintf(pattern, sizeof pattern, "%s\\*", path);
  HANDLE find = FindFirstFileA(pattern, &found);
  if (find == INVALID_HANDLE_VALUE) return;
  do {
    if (!strcmp(found.cFileName, ".") || !strcmp(found.cFileName, "..")) continue;
    if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
      char child[MAX_PATH];
      snprintf(child, sizeof child, "%s\\%s", path, found.cFileName);
      folder_stats(child, files, bytes);
    } else {
      (*files)++;
      *bytes += ((unsigned long long)found.nFileSizeHigh << 32) | found.nFileSizeLow;
    }
  } while (FindNextFileA(find, &found));
  FindClose(find);
}

static int is_disc_image(const char *path);

static int pack_scale(const char *tier) { return !strcmp(tier, "4K") ? 4 : 2; }

static void pack_info(void) {
  char tier[8], dump[MAX_PATH], built[MAX_PATH], text[400];
  unsigned dump_files = 0, built_files = 0;
  unsigned long long dump_bytes = 0, built_bytes = 0;
  combo_read(ID_PACK, tier, sizeof tier);
  path_in_folder(dump, sizeof dump, "texture-dump");
  folder_stats(dump, &dump_files, &dump_bytes);
  if (!strcmp(tier, "Off")) {
    snprintf(text, sizeof text, "Pick 1080p or 4K. Pictures known so far: %u, %.0f MB. Build pack reads the rest from your disc.", dump_files, dump_bytes / 1048576.0);
  } else {
    int scale = pack_scale(tier);
    char sub[32];
    snprintf(sub, sizeof sub, "texture-pack\\%s", tier);
    path_in_folder(built, sizeof built, sub);
    folder_stats(built, &built_files, &built_bytes);
    snprintf(text, sizeof text, "Collected: %u textures, %.0f MB. Estimated %s pack: about %.0f MB. %s", dump_files, dump_bytes / 1048576.0, tier,
             dump_bytes * scale * scale / 1048576.0, built_files ? "" : "Not built yet.");
    if (built_files) {
      size_t at = strlen(text);
      snprintf(text + at, sizeof text - at, "Built: %u textures, %.0f MB.", built_files, built_bytes / 1048576.0);
    }
  }
  SetWindowTextA(item(ID_PACK_INFO), text);
}

static void collect_textures(void) {
  char dump[MAX_PATH];
  path_in_folder(dump, sizeof dump, "texture-dump");
  CreateDirectoryA(dump, 0);
  SetEnvironmentVariableA("WII_RECOMP_TEXTURE_DUMP", dump);
  play();
}

static char pack_disc[MAX_PATH];  // The disc image to take pictures from, or empty.
static volatile int pack_base, pack_span;  // Where this step sits in the whole bar, in percent.
static char pack_step[64];
static DWORD pack_started;

static DWORD WINAPI build_pack(LPVOID argument) {
  int scale = (int)(INT_PTR)argument, result = 0;
  char python[MAX_PATH] = "", command[4 * MAX_PATH], dump[MAX_PATH], out[MAX_PATH], sub[32];
  if (!find_python(python, sizeof python)) {
    PostMessageA(window, WM_PACKDONE, 2, 0);
    return 0;
  }
  snprintf(sub, sizeof sub, "texture-pack\\%s", scale == 4 ? "4K" : "1080p");
  path_in_folder(dump, sizeof dump, "texture-dump");
  path_in_folder(out, sizeof out, sub);
  snprintf(command, sizeof command, "\"%s\" -m pip install --quiet pillow numpy", python);
  pack_base = 0, pack_span = 0, pack_step[0] = 0;
  snprintf(pack_step, sizeof pack_step, "Getting ready");
  run_logged(command, 0);
  if (pack_disc[0]) {
    pack_base = 0, pack_span = 60;
    snprintf(pack_step, sizeof pack_step, "Step 1 of 2: reading pictures from the disc");
    snprintf(command, sizeof command, "\"%s\" \"%s\\recomp\\tools\\extract_textures.py\" \"%s\" \"%s\"", python, folder, pack_disc, dump);
    run_logged(command, 0);
  }
  pack_base = pack_disc[0] ? 60 : 0, pack_span = pack_disc[0] ? 40 : 100;
  snprintf(pack_step, sizeof pack_step, pack_disc[0] ? "Step 2 of 2: upscaling" : "Upscaling");
  snprintf(command, sizeof command, "\"%s\" \"%s\\recomp\\tools\\make_texture_pack.py\" \"%s\" \"%s\" --scale %d", python, folder, dump, out, scale);
  result = run_logged(command, 0) == 0;
  PostMessageA(window, WM_PACKDONE, result, 0);
  return 0;
}

static void begin_pack_build(void) {
  char tier[8], dump[MAX_PATH];
  unsigned files = 0;
  unsigned long long bytes = 0;
  if (busy) return;
  combo_read(ID_PACK, tier, sizeof tier);
  if (!strcmp(tier, "Off")) {
    MessageBoxA(window, "Pick 1080p or 4K first.", APP_NAME, MB_OK | MB_ICONINFORMATION);
    return;
  }
  path_in_folder(dump, sizeof dump, "texture-dump");
  folder_stats(dump, &files, &bytes);
  char disc[MAX_PATH];
  GetWindowTextA(item(ID_PATH), disc, sizeof disc);
  size_t disc_length = strlen(disc);
  if (disc_length > 1 && disc[0] == '"' && disc[disc_length - 1] == '"') memmove(disc, disc + 1, disc_length - 2), disc[disc_length - 2] = 0;
  pack_disc[0] = 0;
  if (GetFileAttributesA(disc) != INVALID_FILE_ATTRIBUTES && is_disc_image(disc)) snprintf(pack_disc, sizeof pack_disc, "%s", disc);
  if (!files && !pack_disc[0]) {
    MessageBoxA(window, "Pick your disc image above first (Build pack reads the game's pictures from it), or press \"Collect textures\" and play.",
                APP_NAME, MB_OK | MB_ICONINFORMATION);
    return;
  }
  busy = 1;
  EnableWindow(item(ID_PACK_BUILD), FALSE);
  pack_started = GetTickCount();
  SendMessageA(item(ID_PACK_BAR), PBM_SETPOS, 0, 0);
  SetWindowTextA(item(ID_PACK_INFO), "Building the pack on this computer. This can take a while...");
  HANDLE thread = CreateThread(0, 0, build_pack, (LPVOID)(INT_PTR)pack_scale(tier), 0, 0);
  if (thread) CloseHandle(thread);
}

static int is_disc_image(const char *path) {
  const char *extensions[] = {".iso", ".rvz", ".wbfs", ".wia", ".ciso", ".gcz", ".tgc"};
  const char *dot = strrchr(path, '.');
  if (!dot) return 0;
  for (size_t i = 0; i < sizeof extensions / sizeof *extensions; i++)
    if (!_stricmp(dot, extensions[i])) return 1;
  return 0;
}

static void begin_install(void) {
  char path[MAX_PATH];
  if (busy) return;
  GetWindowTextA(item(ID_PATH), path, sizeof path);
  size_t length = strlen(path);
  if (length > 1 && path[0] == '"' && path[length - 1] == '"') memmove(path, path + 1, length - 2), path[length - 2] = 0;
  if (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) {
    MessageBoxA(window, "That file can't be found. Pick your disc image with Browse.", APP_NAME, MB_OK | MB_ICONINFORMATION);
    return;
  }
  if (!is_disc_image(path)) {
    MessageBoxA(window, "That is not a Wii disc image (ISO, RVZ, WBFS, WIA, CISO, GCZ or TGC).", APP_NAME, MB_OK | MB_ICONINFORMATION);
    return;
  }
  busy = 1;
  EnableWindow(item(ID_ADD), FALSE);
  EnableWindow(item(ID_BROWSE), FALSE);
  SetWindowTextA(item(ID_LOG), "");
  SendMessageA(item(ID_PROGRESS), PBM_SETPOS, 0, 0);
  SetWindowTextA(item(ID_STATUS), "Working...");
  HANDLE thread = CreateThread(0, 0, build_game, _strdup(path), 0, 0);
  if (thread) CloseHandle(thread);
}

// What the build prints: lines of the form [12/300] are the progress; the rest is the log.
static void take_output(const char *text) {
  static char line[1024];
  static size_t length;
  for (const char *c = text; *c; c++) {
    if (*c != '\n' && *c != '\r') {
      if (length < sizeof line - 1) line[length++] = *c;
      continue;
    }
    line[length] = 0;
    int done, total;
    if (!strncmp(line, "@@ ", 3) && busy && pack_span) {
      int pct = 0, used = 0;
      if (sscanf(line + 3, "%d %n", &pct, &used) >= 1) {
        int overall = pack_base + pct * pack_span / 100;
        DWORD elapsed = (GetTickCount() - pack_started) / 1000;
        char info[256], eta[48] = "";
        if (overall >= 3 && elapsed >= 5) {
          DWORD left = (DWORD)((unsigned long long)elapsed * (100 - overall) / overall);
          snprintf(eta, sizeof eta, " About %lu:%02lu left.", left / 60, left % 60);
        }
        snprintf(info, sizeof info, "%s (%d%%). %s.%s", pack_step, overall, line + 3 + used, eta);
        SendMessageA(item(ID_PACK_BAR), PBM_SETPOS, overall, 0);
        SetWindowTextA(item(ID_PACK_INFO), info);
      }
    } else if (sscanf(line, "[%d/%d]", &done, &total) == 2 && total > 0) {
      char status[64];
      SendMessageA(item(ID_PROGRESS), PBM_SETPOS, done * 100 / total, 0);
      snprintf(status, sizeof status, "Building: %d of %d files", done, total);
      SetWindowTextA(item(ID_STATUS), status);
    } else if (length) {
      if (!strncmp(line, "== ", 3)) SetWindowTextA(item(ID_STATUS), line + 3);
      strcat(line, "\r\n");
      SendMessageA(item(ID_LOG), EM_SETSEL, (WPARAM)-1, (LPARAM)-1);
      SendMessageA(item(ID_LOG), EM_REPLACESEL, 0, (LPARAM)line);
    }
    length = 0;
  }
}

// ---- the window ---------------------------------------------------------------------

static void browse(void) {
  char file[MAX_PATH] = "";
  OPENFILENAMEA open = {sizeof open};
  open.hwndOwner = window;
  open.lpstrFilter = "Wii disc images\0*.iso;*.rvz;*.wbfs;*.wia;*.ciso;*.gcz;*.tgc\0All files\0*.*\0";
  open.lpstrFile = file;
  open.nMaxFile = sizeof file;
  open.lpstrTitle = "Pick your own copy of the game";
  open.lpstrInitialDir = settings.last_folder[0] ? settings.last_folder : 0;
  open.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;
  if (!GetOpenFileNameA(&open)) return;
  SetWindowTextA(item(ID_PATH), file);
  snprintf(settings.last_folder, sizeof settings.last_folder, "%s", file);
  char *slash = strrchr(settings.last_folder, '\\');
  if (slash) *slash = 0;
  launcher_save(&settings);
}

static void open_controllers(void) {
  char path[MAX_PATH];
  path_in_folder(path, sizeof path, "controllers.ini");
  if (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) {
    MessageBoxA(window, "controllers.ini is written the first time the game starts. Play once, then come back here.", APP_NAME, MB_OK | MB_ICONINFORMATION);
    return;
  }
  ShellExecuteA(window, "open", "notepad.exe", path, folder, SW_SHOW);
}

static void make_controls(void) {
  const int top = BANNER_HEIGHT + 22;
  static const char *scales[] = {"1", "3/2", "2", "5/2", "3", "4"}, *aspects[] = {"16:9", "4:3", "Fill"}, *syncs[] = {"on", "off", "mailbox"},
                    *attachments[] = {"nunchuk", "classic", "none"}, *buffers[] = {"60", "100", "150", "200", "300", "400"};
  char text[64];
  static const char *nav[] = {"Library", "Settings", "About"};
  for (int i = 0; i < 3; i++) control(-1, "BUTTON", nav[i], BS_OWNERDRAW, 14, top + i * 52, SIDEBAR_WIDTH - 28, 44, ID_NAV + i);

  control(TAB_PLAY, "STATIC", "YOUR GAMES", 0, 16, top - 4, 300, 20, 0);
  control(TAB_PLAY, "LISTBOX", "", LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | WS_VSCROLL, 16, top + 22, 540, 84, ID_LIST);
  SendMessageA(item(ID_LIST), LB_SETITEMHEIGHT, 0, 80);
  control(TAB_PLAY, "BUTTON", "PLAY", BS_OWNERDRAW, 570, top + 22, 174, 80, ID_PLAY);
  control(TAB_PLAY, "STATIC", "ADD A GAME: pick your own disc image (ISO, RVZ, WBFS, WIA, CISO, GCZ), or drop it on this window.", 0, 16, top + 118, 728, 20, 0);
  control(TAB_PLAY, "EDIT", "", WS_BORDER | ES_AUTOHSCROLL, 16, top + 144, 540, 26, ID_PATH);
  control(TAB_PLAY, "BUTTON", "Browse...", BS_OWNERDRAW, 570, top + 142, 174, 30, ID_BROWSE);
  control(TAB_PLAY, "BUTTON", "Add this game", BS_OWNERDRAW, 16, top + 182, 170, 32, ID_ADD);
  control(TAB_PLAY, "BUTTON", "Add to Steam", BS_OWNERDRAW, 198, top + 182, 150, 32, ID_STEAM);
  control(TAB_PLAY, "STATIC", "", 0, 362, top + 189, 382, 20, ID_STATUS);
  control(TAB_PLAY, PROGRESS_CLASSA, "", PBS_SMOOTH, 16, top + 224, 728, 10, ID_PROGRESS);
  SendMessageA(item(ID_PROGRESS), PBM_SETRANGE, 0, MAKELPARAM(0, 100));
  {
    // Without the theme the bar takes our colours.
    typedef HRESULT(WINAPI * SetTheme)(HWND, LPCWSTR, LPCWSTR);
    HMODULE uxtheme = LoadLibraryA("uxtheme.dll");
    SetTheme set_theme = uxtheme ? (SetTheme)GetProcAddress(uxtheme, "SetWindowTheme") : 0;
    if (set_theme) set_theme(item(ID_PROGRESS), L"", L"");
  }
  SendMessageA(item(ID_PROGRESS), PBM_SETBARCOLOR, 0, COLOR_ACCENT);
  SendMessageA(item(ID_PROGRESS), PBM_SETBKCOLOR, 0, COLOR_PANEL);
  control(TAB_PLAY, "EDIT", "", WS_BORDER | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, 16, top + 246, 728, 190, ID_LOG);
  SendMessageA(item(ID_LOG), EM_LIMITTEXT, 8 * 1024 * 1024, 0);

  const struct { const char *label; int id; const char *const *values; int count; const char *current; const char *hint; } rows[] = {
      {"Picture size (times the Wii's)", ID_SCALE, scales, 6, settings.scale, "Higher is sharper and needs a stronger graphics card."},
      {"Screen shape", ID_ASPECT, aspects, 3, settings.aspect, "Wide (16:9), classic 4:3, or Fill to stretch to the whole window."},
      {"Vertical sync", ID_VSYNC, syncs, 3, settings.vsync, "Off shows pictures at once and can tear."},
      {"Wii Remote attachment", ID_ATTACH, attachments, 3, settings.attachment, "F2 changes it while playing."}};
  for (int i = 0; i < 4; i++) {
    int y = top + 6 + i * 34;
    control(TAB_SETTINGS, "STATIC", rows[i].label, 0, 16, y + 4, 220, 20, 0);
    control(TAB_SETTINGS, "COMBOBOX", "", CBS_DROPDOWNLIST | WS_VSCROLL, 244, y, 120, 200, rows[i].id);
    combo_fill(rows[i].id, rows[i].values, rows[i].count, rows[i].current);
    control(TAB_SETTINGS, "STATIC", rows[i].hint, 0, 376, y + 4, 370, 20, 0);
  }
  int y = top + 6 + 4 * 34;
  control(TAB_SETTINGS, "BUTTON", "Start fullscreen (F11 or Alt+Enter switches while playing)", BS_AUTOCHECKBOX, 16, y, 600, 22, ID_FULLSCREEN);
  control(TAB_SETTINGS, "BUTTON", "Keep a shader cache (fewer hitches after the first run)", BS_AUTOCHECKBOX, 16, y + 26, 600, 22, ID_SHADERS);
  control(TAB_SETTINGS, "BUTTON", "Back up my saves each time the game starts (the last 10 are kept)", BS_AUTOCHECKBOX, 16, y + 52, 600, 22, ID_BACKUPS);
  control(TAB_SETTINGS, "BUTTON", "Start the game at once when opened (hold Shift to see this window)", BS_AUTOCHECKBOX, 16, y + 78, 600, 22, ID_AUTOPLAY);
  CheckDlgButton(window, ID_FULLSCREEN, settings.fullscreen);
  CheckDlgButton(window, ID_SHADERS, settings.shader_cache);
  CheckDlgButton(window, ID_BACKUPS, settings.save_backups);
  CheckDlgButton(window, ID_AUTOPLAY, settings.auto_play);
  control(TAB_SETTINGS, "BUTTON", "Show the frame rate in the window title (F9 switches while playing)", BS_AUTOCHECKBOX, 16, y + 104, 600, 22, ID_FPS);
  CheckDlgButton(window, ID_FPS, settings.show_fps);
  y += 22;
  control(TAB_SETTINGS, "STATIC", "Audio buffer (ms)", 0, 16, y + 154, 220, 20, 0);
  control(TAB_SETTINGS, "COMBOBOX", "", CBS_DROPDOWNLIST | WS_VSCROLL, 244, y + 150, 120, 200, ID_AUDIO_BUFFER);
  combo_fill(ID_AUDIO_BUFFER, buffers, 6, settings.audio_buffer);
  control(TAB_SETTINGS, "STATIC", "Raise it if you hear crackling.", 0, 376, y + 154, 370, 20, 0);
  control(TAB_SETTINGS, "STATIC", "Volume (percent)", 0, 16, y + 112, 220, 20, 0);
  control(TAB_SETTINGS, TRACKBAR_CLASSA, "", TBS_AUTOTICKS, 244, y + 106, 300, 32, ID_VOLUME);
  SendMessageA(item(ID_VOLUME), TBM_SETRANGE, 1, MAKELPARAM(0, 200));
  SendMessageA(item(ID_VOLUME), TBM_SETTICFREQ, 25, 0);
  SendMessageA(item(ID_VOLUME), TBM_SETPOS, 1, settings.volume);
  snprintf(text, sizeof text, "%d", settings.volume);
  control(TAB_SETTINGS, "STATIC", text, 0, 556, y + 112, 60, 20, ID_VOLUME_TEXT);
  { static const char *tiers[3] = {"Off", "1080p", "4K"};
    control(TAB_SETTINGS, "STATIC", "Enhanced Pack", 0, 16, y + 184, 220, 20, 0);
    control(TAB_SETTINGS, "COMBOBOX", "", CBS_DROPDOWNLIST | WS_VSCROLL, 244, y + 180, 120, 200, ID_PACK);
    combo_fill(ID_PACK, tiers, 3, settings.pack_tier);
    control(TAB_SETTINGS, "BUTTON", "Collect textures", BS_OWNERDRAW, 376, y + 178, 160, 28, ID_PACK_COLLECT);
    control(TAB_SETTINGS, "BUTTON", "Build pack", BS_OWNERDRAW, 548, y + 178, 130, 28, ID_PACK_BUILD);
    control(TAB_SETTINGS, "STATIC", "", 0, 16, y + 282, 728, 40, ID_PACK_INFO); pack_info();
    control(TAB_SETTINGS, PROGRESS_CLASSA, "", PBS_SMOOTH, 16, y + 326, 728, 10, ID_PACK_BAR);
    SendMessageA(item(ID_PACK_BAR), PBM_SETRANGE, 0, MAKELPARAM(0, 100));
    {
      typedef HRESULT(WINAPI * SetTheme)(HWND, LPCWSTR, LPCWSTR);
      HMODULE uxtheme = LoadLibraryA("uxtheme.dll");
      SetTheme set_theme = uxtheme ? (SetTheme)GetProcAddress(uxtheme, "SetWindowTheme") : 0;
      if (set_theme) set_theme(item(ID_PACK_BAR), L"", L"");
    }
    SendMessageA(item(ID_PACK_BAR), PBM_SETBARCOLOR, 0, COLOR_ACCENT);
    SendMessageA(item(ID_PACK_BAR), PBM_SETBKCOLOR, 0, COLOR_PANEL); }
  control(TAB_SETTINGS, "BUTTON", "Edit the controls...", BS_OWNERDRAW, 16, y + 214, 200, 30, ID_CONTROLS);
  control(TAB_SETTINGS, "BUTTON", "Open the game folder", BS_OWNERDRAW, 228, y + 214, 200, 30, ID_FOLDER);
  control(TAB_SETTINGS, "BUTTON", "Save settings", BS_OWNERDRAW, 440, y + 214, 200, 30, ID_SAVE);
  control(TAB_SETTINGS, "STATIC", "", 0, 652, y + 220, 100, 20, ID_SAVED);
  control(TAB_SETTINGS, "STATIC", "A running game picks up volume, frame rate display and fullscreen at once; the rest next start.", 0, 16, y + 252, 728, 20, 0);

  snprintf(text, sizeof text, APP_NAME " %s", APP_VERSION);
  control(TAB_ABOUT, "STATIC",
          "Rabbits Gone plays Rabbids Go Home (Wii) on a PC, as native software, from your own copy of the game. "
          "It holds no game data.\r\n\r\nDeveloped by Zorba01. A fan project.\r\n\r\n"
          "It is built on Wii Recomp by Zontex (https://github.com/Zontex/wii-recomp), and is free software under the "
          "GNU General Public License, version 3 or later.\r\n\r\n"
          "Not affiliated with or endorsed by Nintendo or Ubisoft.\r\n\r\n"
          "Where things are: settings in launcher-settings.ini, controls in controllers.ini, saves in saves\\, "
          "backups in SaveBackups\\, and the messages from the last game run in logs\\last-run.log. "
          "If something goes wrong, that file is what to send along.",
          0, 16, top, 728, 300, ID_ABOUT_TEXT);
  show_tab(start_tab);
}

static LRESULT CALLBACK window_proc(HWND handle, UINT message, WPARAM wparam, LPARAM lparam) {
  switch (message) {
  case WM_CREATE:
    window = handle;
    DragAcceptFiles(handle, TRUE);
    return 0;
  case WM_CTLCOLORSTATIC:
  case WM_CTLCOLORBTN: {
    HDC dc = (HDC)wparam;
    SetTextColor(dc, COLOR_TEXT);
    SetBkColor(dc, COLOR_BACK);
    return (LRESULT)dark_brush;
  }
  case WM_CTLCOLOREDIT:
  case WM_CTLCOLORLISTBOX: {
    HDC dc = (HDC)wparam;
    SetTextColor(dc, COLOR_TEXT);
    SetBkColor(dc, COLOR_PANEL);
    return (LRESULT)panel_brush;
  }
  case WM_PAINT: {
    PAINTSTRUCT paint;
    HDC dc = BeginPaint(handle, &paint);
    RECT client;
    GetClientRect(handle, &client);
    if (banner) {
      BITMAP info;
      GetObjectA(banner, sizeof info, &info);
      HDC memory = CreateCompatibleDC(dc);
      HGDIOBJ old = SelectObject(memory, banner);
      SetStretchBltMode(dc, HALFTONE);
      StretchBlt(dc, shift_x, 0, DESIGN_WIDTH, BANNER_HEIGHT, memory, 0, 0, info.bmWidth, info.bmHeight, SRCCOPY);
      if (shift_x > 0) {
        StretchBlt(dc, 0, 0, shift_x, BANNER_HEIGHT, memory, 0, 0, 1, info.bmHeight, SRCCOPY);
        StretchBlt(dc, shift_x + DESIGN_WIDTH, 0, client.right - shift_x - DESIGN_WIDTH, BANNER_HEIGHT, memory, info.bmWidth - 1, 0, 1, info.bmHeight, SRCCOPY);
      }
      SelectObject(memory, old);
      DeleteDC(memory);
    }
    HPEN line = CreatePen(PS_SOLID, 1, RGB(60, 54, 46));
    HGDIOBJ old_pen = SelectObject(dc, line);
    MoveToEx(dc, shift_x + SIDEBAR_WIDTH, BANNER_HEIGHT + 14, 0);
    LineTo(dc, shift_x + SIDEBAR_WIDTH, client.bottom - 14);
    SelectObject(dc, old_pen);
    DeleteObject(line);
    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ old_font = SelectObject(dc, small_font);
    char text[64];
    SetTextColor(dc, COLOR_ACCENT);
    snprintf(text, sizeof text, "Version %s", APP_VERSION);
    RECT version = {shift_x + 14, client.bottom - 58, shift_x + SIDEBAR_WIDTH - 14, client.bottom - 38};
    DrawTextA(dc, text, -1, &version, DT_LEFT | DT_SINGLELINE);
    SetTextColor(dc, COLOR_DIM);
    RECT developer = {shift_x + 14, client.bottom - 38, shift_x + SIDEBAR_WIDTH - 14, client.bottom - 18};
    DrawTextA(dc, "Developed by Zorba01", -1, &developer, DT_LEFT | DT_SINGLELINE);
    SelectObject(dc, old_font);
    EndPaint(handle, &paint);
    return 0;
  }
  case WM_SIZE: {
    int width = LOWORD(lparam);
    shift_x = width > DESIGN_WIDTH ? (width - DESIGN_WIDTH) / 2 : 0;
    for (int i = 0; i < item_count; i++)
      SetWindowPos(items[i].handle, 0, items[i].x + shift_x, items[i].y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    InvalidateRect(handle, 0, TRUE);
    return 0;
  }
  case WM_GETMINMAXINFO: {
    MINMAXINFO *limits = (MINMAXINFO *)lparam;
    RECT frame = {0, 0, DESIGN_WIDTH, 760};
    AdjustWindowRect(&frame, WS_OVERLAPPEDWINDOW, FALSE);
    limits->ptMinTrackSize.x = frame.right - frame.left;
    limits->ptMinTrackSize.y = frame.bottom - frame.top;
    return 0;
  }
  case WM_MEASUREITEM: {
    MEASUREITEMSTRUCT *measure = (MEASUREITEMSTRUCT *)lparam;
    measure->itemHeight = 80;
    return TRUE;
  }
  case WM_DRAWITEM: {
    DRAWITEMSTRUCT *draw = (DRAWITEMSTRUCT *)lparam;
    if (draw->CtlType == ODT_BUTTON) {
      int id = (int)draw->CtlID, nav = id >= ID_NAV_PLAY && id <= ID_NAV_ABOUT;
      int primary = id == ID_PLAY || id == ID_ADD || id == ID_SAVE;
      int active = nav && id - ID_NAV_PLAY == current_tab, pressed = draw->itemState & ODS_SELECTED, off = draw->itemState & ODS_DISABLED;
      COLORREF fill = primary ? (off ? RGB(90, 80, 50) : pressed ? RGB(200, 154, 44) : COLOR_ACCENT) : active ? RGB(58, 48, 30) : pressed ? RGB(52, 48, 60) : COLOR_PANEL;
      COLORREF edge = active ? COLOR_ACCENT : primary ? fill : RGB(64, 58, 52);
      RECT box = draw->rcItem;
      FillRect(draw->hDC, &box, dark_brush);
      HBRUSH brush = CreateSolidBrush(fill);
      HPEN pen = CreatePen(PS_SOLID, active ? 2 : 1, edge);
      HGDIOBJ old_brush = SelectObject(draw->hDC, brush), old_pen = SelectObject(draw->hDC, pen);
      RoundRect(draw->hDC, box.left, box.top, box.right - 1, box.bottom - 1, 12, 12);
      SelectObject(draw->hDC, old_brush);
      SelectObject(draw->hDC, old_pen);
      DeleteObject(brush);
      DeleteObject(pen);
      char label[64];
      GetWindowTextA(draw->hwndItem, label, sizeof label);
      SetBkMode(draw->hDC, TRANSPARENT);
      SetTextColor(draw->hDC, primary ? RGB(26, 20, 8) : active ? COLOR_ACCENT : COLOR_TEXT);
      HGDIOBJ old_font = SelectObject(draw->hDC, id == ID_PLAY ? big_font : font);
      RECT text = box;
      if (nav) text.left += 18;
      DrawTextA(draw->hDC, label, -1, &text, (nav ? DT_LEFT : DT_CENTER) | DT_VCENTER | DT_SINGLELINE);
      SelectObject(draw->hDC, old_font);
      return TRUE;
    }
    if (draw->CtlID != ID_LIST || (int)draw->itemID < 0) return TRUE;
    char name[MAX_PATH];
    SendMessageA(draw->hwndItem, LB_GETTEXT, draw->itemID, (LPARAM)name);
    char *dot = strrchr(name, '.');
    if (dot) *dot = 0;
    RECT card = draw->rcItem;
    FillRect(draw->hDC, &card, dark_brush);
    InflateRect(&card, -2, -3);
    int selected = draw->itemState & ODS_SELECTED;
    HBRUSH fill = CreateSolidBrush(selected ? RGB(58, 48, 30) : COLOR_PANEL);
    HPEN edge = CreatePen(PS_SOLID, selected ? 2 : 1, selected ? COLOR_ACCENT : RGB(64, 58, 52));
    HGDIOBJ old_brush = SelectObject(draw->hDC, fill), old_pen = SelectObject(draw->hDC, edge);
    RoundRect(draw->hDC, card.left, card.top, card.right, card.bottom, 12, 12);
    SelectObject(draw->hDC, old_brush);
    SelectObject(draw->hDC, old_pen);
    DeleteObject(fill);
    DeleteObject(edge);
    // A cover tile in the artwork's gold, then the game's name.
    RECT tile = {card.left + 10, card.top + 10, card.left + 10 + 44, card.bottom - 10};
    HBRUSH gold = CreateSolidBrush(COLOR_ACCENT);
    FillRect(draw->hDC, &tile, gold);
    DeleteObject(gold);
    SetBkMode(draw->hDC, TRANSPARENT);
    SetTextColor(draw->hDC, RGB(26, 20, 8));
    HGDIOBJ old_font = SelectObject(draw->hDC, big_font);
    DrawTextA(draw->hDC, "RG", -1, &tile, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SetTextColor(draw->hDC, COLOR_TEXT);
    RECT line = {tile.right + 14, card.top + 10, card.right - 12, card.top + 42};
    DrawTextA(draw->hDC, name, -1, &line, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    SelectObject(draw->hDC, font);
    SetTextColor(draw->hDC, COLOR_DIM);
    RECT sub = {tile.right + 14, card.top + 42, card.right - 12, card.bottom - 6};
    DrawTextA(draw->hDC, "Installed and ready. Press Play.", -1, &sub, DT_LEFT | DT_SINGLELINE);
    SelectObject(draw->hDC, old_font);
    return TRUE;
  }
  case WM_COMMAND: {
    int id = LOWORD(wparam), code = HIWORD(wparam);
    if (id >= ID_NAV_PLAY && id <= ID_NAV_ABOUT) show_tab(id - ID_NAV_PLAY);
    else if (id == ID_STEAM) {
      char exe[MAX_PATH], game[MAX_PATH] = "", name[128], message[400];
      int at = (int)SendMessageA(item(ID_LIST), LB_GETCURSEL, 0, 0);
      GetModuleFileNameA(0, exe, sizeof exe);
      if (at >= 0) {
        SendMessageA(item(ID_LIST), LB_GETTEXT, at, (LPARAM)name);
        snprintf(game, sizeof game, "%s\\games\\%s.wrd", folder, name);
      }
      int result = steam_add_shortcut(folder, exe, game, message, sizeof message);
      MessageBoxA(window, message, APP_NAME, MB_OK | (result ? MB_ICONINFORMATION : MB_ICONWARNING));
    }
    else if (id == ID_PLAY) play();
    else if (id == ID_LIST && code == LBN_DBLCLK) play();
    else if (id == ID_BROWSE) browse();
    else if (id == ID_ADD) begin_install();
    else if (id == ID_PACK && code == CBN_SELCHANGE) pack_info();
    else if (id == ID_PACK_COLLECT) collect_textures();
    else if (id == ID_PACK_BUILD) begin_pack_build();
    else if (id == ID_CONTROLS) open_controllers();
    else if (id == ID_FOLDER) ShellExecuteA(window, "open", folder, 0, 0, SW_SHOW);
    else if (id == ID_SAVE) {
      settings_collect();
      SetWindowTextA(item(ID_SAVED), launcher_save(&settings) ? "Saved." : "Could not save the settings file.");
    }
    return 0;
  }
  case WM_HSCROLL: {
    char text[16];
    snprintf(text, sizeof text, "%d", (int)SendMessageA(item(ID_VOLUME), TBM_GETPOS, 0, 0));
    SetWindowTextA(item(ID_VOLUME_TEXT), text);
    return 0;
  }
  case WM_DROPFILES: {
    char dropped[MAX_PATH];
    if (DragQueryFileA((HDROP)wparam, 0, dropped, sizeof dropped)) {
      SetWindowTextA(item(ID_PATH), dropped);
      show_tab(TAB_PLAY);
    }
    DragFinish((HDROP)wparam);
    return 0;
  }
  case WM_LOG:
    take_output((char *)lparam);
    free((void *)lparam);
    return 0;
  case WM_FINISHED:
    busy = 0;
    EnableWindow(item(ID_ADD), TRUE);
    EnableWindow(item(ID_BROWSE), TRUE);
    refresh_games();
    if (wparam) {
      SendMessageA(item(ID_PROGRESS), PBM_SETPOS, 100, 0);
      SetWindowTextA(item(ID_STATUS), "Done. Press Play.");
    } else {
      SetWindowTextA(item(ID_STATUS), "That did not finish; the log above says why.");
    }
    return 0;
  case WM_PACKDONE:
    busy = 0;
    EnableWindow(item(ID_PACK_BUILD), TRUE);
    SendMessageA(item(ID_PACK_BAR), PBM_SETPOS, wparam == 1 ? 100 : 0, 0);
    pack_span = 0;
    pack_info();
    if (wparam == 2) MessageBoxA(window, "Building a pack needs Python 3 (free). Install it, then try again.", APP_NAME, MB_OK | MB_ICONWARNING);
    else if (!wparam) MessageBoxA(window, "The pack could not be built. Check that the collected textures are still there.", APP_NAME, MB_OK | MB_ICONWARNING);
    return 0;
  case WM_CLOSE:
    if (busy && MessageBoxA(handle, "The game is still being built. Close anyway?", APP_NAME, MB_YESNO | MB_ICONWARNING) != IDYES) return 0;
    break;
  case WM_DESTROY:
    PostQuitMessage(0);
    return 0;
  }
  return DefWindowProcA(handle, message, wparam, lparam);
}

// Visual styles for the controls, without a resource file: the manifest is written out and
// activated before any control is made.
static void use_visual_styles(void) {
  static const char manifest[] =
      "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?><assembly xmlns=\"urn:schemas-microsoft-com:asm.v1\" manifestVersion=\"1.0\">"
      "<dependency><dependentAssembly><assemblyIdentity type=\"win32\" name=\"Microsoft.Windows.Common-Controls\" version=\"6.0.0.0\" "
      "processorArchitecture=\"*\" publicKeyToken=\"6595b64144ccf1df\" language=\"*\"/></dependentAssembly></dependency></assembly>";
  char path[MAX_PATH];
  GetTempPathA(sizeof path, path);
  strcat(path, "RabbitsGone-controls.manifest");
  FILE *file = fopen(path, "wb");
  if (!file) return;
  fwrite(manifest, 1, sizeof manifest - 1, file);
  fclose(file);
  ACTCTXA context = {sizeof context};
  context.lpSource = path;
  HANDLE handle = CreateActCtxA(&context);
  ULONG_PTR cookie;
  if (handle != INVALID_HANDLE_VALUE) ActivateActCtx(handle, &cookie);
}

int launcher_run(int settings_only) {
  start_tab = settings_only ? TAB_SETTINGS : TAB_PLAY;
  if (!launcher_app_folder(folder, sizeof folder)) return 1;
  FreeConsole();
  launcher_load(&settings);
  use_visual_styles();
  INITCOMMONCONTROLSEX controls = {sizeof controls, ICC_TAB_CLASSES | ICC_PROGRESS_CLASS | ICC_BAR_CLASSES};
  InitCommonControlsEx(&controls);
  font = CreateFontA(-15, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
  big_font = CreateFontA(-26, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
  small_font = CreateFontA(-13, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
  banner = LoadBitmapA(GetModuleHandleA(0), MAKEINTRESOURCEA(2));
  WNDCLASSA class_info = {0};
  class_info.lpfnWndProc = window_proc;
  class_info.hInstance = GetModuleHandleA(0);
  class_info.hCursor = LoadCursorA(0, IDC_ARROW);
  class_info.hIcon = LoadIconA(class_info.hInstance, MAKEINTRESOURCEA(1));
  dark_brush = CreateSolidBrush(COLOR_BACK);
  panel_brush = CreateSolidBrush(COLOR_PANEL);
  class_info.hbrBackground = dark_brush;
  class_info.lpszClassName = "RabbitsGoneLauncher";
  RegisterClassA(&class_info);
  RECT size = {0, 0, DESIGN_WIDTH, 760};
  AdjustWindowRect(&size, WS_OVERLAPPEDWINDOW, FALSE);
  char title[64];
  snprintf(title, sizeof title, APP_NAME " %s", APP_VERSION);
  CreateWindowExA(WS_EX_ACCEPTFILES, class_info.lpszClassName, title, WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                  CW_USEDEFAULT, CW_USEDEFAULT, size.right - size.left, size.bottom - size.top, 0, 0, class_info.hInstance, 0);
  if (!window) return 1;
  make_controls();
  refresh_games();
  MSG message;
  while (GetMessageA(&message, 0, 0, 0) > 0) {
    TranslateMessage(&message);
    DispatchMessageA(&message);
  }
  return 0;
}
